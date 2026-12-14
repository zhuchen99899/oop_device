#include "lab_ip5389h.h"

static uint32_t ticks(uint32_t ms)
{
    return (uint32_t)(((uint64_t)ms * osKernelGetTickFreq() + 999U) / 1000U);
}
static elab_ip5389h_t *chip(elab_device_t *dev)
{
    return dev && dev->attr.type == ELAB_DEVICE_IP5389H ? (elab_ip5389h_t *)dev : NULL;
}
static bool writable(uint8_t reg)
{
    return reg <= 0x0eU || (reg >= 0x21U && reg <= 0x2dU);
}
static elab_err_t listen(elab_ip5389h_t *c, bool sleep)
{
    bool high = false;
    elab_gpio_int_flags_t flags =
        sleep && c->super.wakeup_enabled ? ELAB_GPIO_INT_EDGE_RISING :
                                           ELAB_GPIO_INT_DISABLED;
    elab_err_t ret = elab_gpio_pin_configure_spec(c->int_gpio, ELAB_GPIO_INPUT);
    if (ret == ELAB_OK && sleep)
    {
        ret = elab_gpio_pin_get_raw_spec(c->int_gpio, &high);
        c->int_high = high;
    }
    c->irq_armed = ret == ELAB_OK && flags != ELAB_GPIO_INT_DISABLED;
    if (ret == ELAB_OK)
        ret = elab_gpio_pin_interrupt_configure_spec(c->int_gpio, flags);
    if (ret != ELAB_OK) c->irq_armed = false;
    return ret;
}
static void int_edge(const elab_gpio_controller_t *gpio,
                     elab_gpio_callback_t *callback, uint32_t pins)
{
    elab_ip5389h_t *c = callback->user_data;
    bool high = false;
    (void)gpio; (void)pins;
    /* Mask the wake line after its first edge, until the next STOP entry. */
    (void)elab_gpio_pin_interrupt_configure_spec(c->int_gpio,
                                                 ELAB_GPIO_INT_DISABLED);
    c->irq_armed = false;
    if (elab_gpio_pin_get_raw_spec(c->int_gpio, &high) == ELAB_OK)
    {
        c->rise_tick = osKernelGetTickCount();
        c->int_high = high;
        c->edge_sequence++;
    }
}
static elab_err_t end_session(elab_ip5389h_t *c, elab_err_t ret)
{
    elab_err_t release_ret = listen(c, false);
    if (ret == ELAB_OK) ret = release_ret;
    if (ret != ELAB_OK) c->io_error_count++;
    c->last_error = ret;
    (void)osMutexRelease(c->mutex);
    return ret;
}
static elab_err_t begin_session(elab_ip5389h_t *c)
{
    uint32_t wait = ticks(c->config.wake_delay_ms);
    elab_err_t ret;
    if (osMutexAcquire(c->mutex, ticks(c->config.timeout_ms)) != osOK)
    {
        c->io_error_count++;
        return ELAB_ERR_TIMEOUT;
    }
    if (c->suspended || c->i2c->pm_state != ELAB_DEVICE_PM_ACTIVE)
    {
        (void)osMutexRelease(c->mutex);
        return ELAB_ERR_BUSY;
    }
    ret = elab_gpio_pin_interrupt_configure_spec(c->int_gpio, ELAB_GPIO_INT_DISABLED);
    /* Holding INT high is the documented way to inhibit sleep during I2C.
     * While listening INT can fall, but then NO I2C is in flight (16 ms rule). */
    if (ret == ELAB_OK)
        ret = elab_gpio_pin_configure_spec(c->int_gpio, ELAB_GPIO_OUTPUT_ACTIVE);
    /* A full wait after taking ownership also covers unobserved edges during
     * thread preemption and stopped SysTick time across system sleep. */
    if (ret == ELAB_OK && osDelay(wait) != osOK) ret = ELAB_ERROR;
    if (ret != ELAB_OK) return end_session(c, ret);
    return ELAB_OK;
}
static elab_err_t read_byte(elab_ip5389h_t *c, uint8_t reg, uint8_t *value)
{
    elab_err_t ret = ELAB_ERR_IO;
    for (uint32_t i = 0; i < c->config.retries; ++i)
    {
        elab_i2c_msg_t msgs[2] = {
            { .write = true, .len = 1U, .buffer = &reg, .address_delay_us = 60U },
            { .write = false, .len = 1U, .buffer = value, .address_delay_us = 60U }
        };
        int32_t result = elab_i2c_xfer_msgs(c->i2c, msgs, 2U, ticks(c->config.timeout_ms));
        ret = result == 2 ? ELAB_OK : (elab_err_t)result;
        if (ret == ELAB_OK || ret == ELAB_ERR_BUSY || ret == ELAB_ERR_INVALID) break;
    }
    return ret;
}
static elab_err_t write_byte(elab_ip5389h_t *c, uint8_t reg, uint8_t value)
{
    uint8_t data[2] = { reg, value };
    /* Preserve the old board driver's conservative timing, not a claim that
     * the generic I2C spec requires these extra gaps. */
    elab_i2c_msg_t msg = { .write = true, .len = 2U, .buffer = data,
                          .address_delay_us = 60U, .byte_delay_us = 1000U };
    return elab_i2c_xfer(c->i2c, msg, ticks(c->config.timeout_ms));
}
static elab_err_t update(elab_ip5389h_t *c, uint8_t reg, uint8_t mask, uint8_t value)
{
    uint8_t old;
    elab_err_t ret = read_byte(c, reg, &old);
    if (ret == ELAB_OK)
        ret = write_byte(c, reg, (uint8_t)((old & ~mask) | (value & mask)));
    return ret;
}
static uint8_t verification_mask(uint8_t reg)
{
    /* Ignore reserved bits and self-clearing commands during readback. */
    switch (reg)
    {
        case 0x00: return 0xbfU;
        case 0x07: case 0x21: case 0x0e: return 0x3fU;
        case 0x08: return 0x7fU;
        case 0x0c: return 0xf0U;
        default: return 0xffU;
    }
}
elab_err_t elab_ip5389h_initialize(elab_device_t *dev)
{
    elab_ip5389h_t *c = chip(dev);
    elab_err_t ret;
    uint8_t value;
    if (!c) return ELAB_ERR_INVALID;
    ret = begin_session(c);
    if (ret != ELAB_OK) return ret;
    c->initialized = false;
    for (uint32_t i = 0; i < c->config.init_count && ret == ELAB_OK; ++i)
    {
        const elab_ip5389h_reg_setting_t *s = &c->config.init[i];
        /* Full masks preserve exact legacy writes, without redundant reads. */
        ret = s->mask == 0xffU ? write_byte(c, s->reg, s->value) :
                                update(c, s->reg, s->mask, s->value);
        if (ret == ELAB_OK) ret = read_byte(c, s->reg, &value);
        if (ret == ELAB_OK && ((value ^ s->value) & s->mask & verification_mask(s->reg)))
            ret = ELAB_ERR_IO;
    }
    c->initialized = ret == ELAB_OK;
    return end_session(c, ret);
}
elab_err_t elab_ip5389h_read_reg(elab_device_t *dev, uint8_t reg, uint8_t *value)
{
    elab_ip5389h_t *c = chip(dev);
    elab_err_t ret;
    uint8_t sample;
    if (!c || !value || reg > 0x77U) return ELAB_ERR_INVALID;
    ret = begin_session(c);
    if (ret != ELAB_OK) return ret;
    ret = read_byte(c, reg, &sample);
    ret = end_session(c, ret);
    if (ret == ELAB_OK) *value = sample;
    return ret;
}
elab_err_t elab_ip5389h_write_reg(elab_device_t *dev, uint8_t reg, uint8_t value)
{
    elab_ip5389h_t *c = chip(dev);
    elab_err_t ret;
    if (!c || !writable(reg)) return ELAB_ERR_INVALID;
    ret = begin_session(c);
    if (ret != ELAB_OK) return ret;
    return end_session(c, write_byte(c, reg, value));
}
elab_err_t elab_ip5389h_update_bits(elab_device_t *dev, uint8_t reg,
                                   uint8_t mask, uint8_t value)
{
    elab_ip5389h_t *c = chip(dev);
    elab_err_t ret;
    if (!c || !writable(reg) || !mask || (value & ~mask)) return ELAB_ERR_INVALID;
    ret = begin_session(c);
    if (ret != ELAB_OK) return ret;
    return end_session(c, update(c, reg, mask, value));
}
elab_err_t elab_ip5389h_read_status(elab_device_t *dev, elab_ip5389h_status_t *status)
{
    elab_ip5389h_t *c = chip(dev);
    elab_ip5389h_status_t s = {0};
    elab_err_t ret;
    if (!c || !status) return ELAB_ERR_INVALID;
    c->status_read_count++;
    ret = begin_session(c);
    if (ret != ELAB_OK) return ret;
    ret = read_byte(c, 0x30, &s.soc_percent);
    if (ret == ELAB_OK) ret = read_byte(c, 0x31, &s.raw31);
    if (ret == ELAB_OK) ret = read_byte(c, 0x32, &s.raw32);
    if (ret == ELAB_OK) ret = read_byte(c, 0x33, &s.raw33);
    if (ret == ELAB_OK) ret = read_byte(c, 0x38, &s.raw38);
    if (ret == ELAB_OK && s.soc_percent > 100U) ret = ELAB_ERR_IO;
    s.stage = (elab_ip5389h_charge_stage_t)(s.raw31 & 7U);
    s.input_present = (s.raw33 & 0xa0U) != 0;
    s.charging = (s.raw31 & 0x20U) && s.stage >= ELAB_IP5389H_TRICKLE &&
                  s.stage <= ELAB_IP5389H_CONSTANT_VOLTAGE;
    s.full = (s.raw31 & 0x10U) || s.stage == ELAB_IP5389H_FULL;
    s.discharging = (s.raw31 & 8U) != 0;
    s.input_overvoltage = (s.raw33 & 0x50U) != 0;
    s.system_overcurrent = (s.raw38 & 0x20U) != 0;
    s.system_short_circuit = (s.raw38 & 0x10U) != 0;
    s.sampled_tick = osKernelGetTickCount();
    ret = end_session(c, ret);
    if (ret == ELAB_OK) *status = s;
    return ret;
}
static elab_err_t read_word(elab_ip5389h_t *c, uint8_t low, uint16_t *word)
{
    uint8_t h1, l, h2;
    elab_err_t ret;
    for (uint32_t i = 0; i < 3U; ++i)
    {
        ret = read_byte(c, low + 1U, &h1);
        if (ret == ELAB_OK) ret = read_byte(c, low, &l);
        if (ret == ELAB_OK) ret = read_byte(c, low + 1U, &h2);
        if (ret != ELAB_OK) return ret;
        if (h1 == h2) { *word = (uint16_t)((h1 << 8) | l); return ELAB_OK; }
    }
    return ELAB_ERR_BUSY;
}
elab_err_t elab_ip5389h_read_measurements(elab_device_t *dev,
                                         elab_ip5389h_measurements_t *out)
{
    elab_ip5389h_t *c = chip(dev);
    elab_ip5389h_measurements_t s = {0};
    uint16_t raw;
    elab_err_t ret;
    if (!c || !out) return ELAB_ERR_INVALID;
    ret = begin_session(c);
    if (ret != ELAB_OK) return ret;
#define SAMPLE(_reg, _field, _num, _den) \
    if (ret == ELAB_OK) { \
        ret = read_word(c, _reg, &raw); \
        if (ret == ELAB_OK) s._field = (uint32_t)(((uint64_t)raw * (_num) + (_den)/2U) / (_den)); \
    }
    SAMPLE(0x50U, battery_mv, 26855U, 10000U)
    SAMPLE(0x52U, system_mv, 21484375U, 10000000U)
    SAMPLE(0x54U, input_ma, 548U, 1000U)
    SAMPLE(0x56U, vout1_ma, 548U, 1000U)
    SAMPLE(0x58U, vout2_ma, 548U, 1000U)
    SAMPLE(0x5aU, vbus1_ma, 548U, 1000U)
    SAMPLE(0x4eU, vbus2_ma, 548U, 1000U)
    SAMPLE(0x6eU, battery_ma, 1096U, 1000U)
    SAMPLE(0x70U, system_ma, 1096U, 1000U)
    SAMPLE(0x74U, system_mw, 19292U, 1000U)
#undef SAMPLE
    s.sampled_tick = osKernelGetTickCount();
    ret = end_session(c, ret);
    if (ret == ELAB_OK) *out = s;
    return ret;
}
elab_err_t elab_ip5389h_set_enabled(elab_device_t *dev, bool charging, bool output)
{
    return elab_ip5389h_update_bits(dev, 0x00, 3U,
                                    (charging ? 1U : 0U) | (output ? 2U : 0U));
}
elab_err_t elab_ip5389h_set_charge_voltage(elab_device_t *dev, uint32_t mv)
{
    if (mv < 3600U || mv > 4400U || mv % 10U) return ELAB_ERR_INVALID;
    return elab_ip5389h_update_bits(dev, 0x0d, 0xff, (uint8_t)((mv - 3600U) / 10U));
}
elab_err_t elab_ip5389h_set_low_voltage(elab_device_t *dev, uint32_t mv)
{
    if (mv < 2750U || mv > 3150U || (mv - 2750U) % 100U) return ELAB_ERR_INVALID;
    return elab_ip5389h_update_bits(dev, 0x0e, 0x38, (uint8_t)(((mv - 2750U) / 100U) << 3));
}
elab_err_t elab_ip5389h_set_port_power(elab_device_t *dev, uint8_t port,
                                      uint32_t input_w, uint32_t output_w)
{
    static const uint8_t p1[] = {27, 30, 45, 60, 65, 100};
    static const uint8_t p2[] = {18, 27, 30, 45, 60};
    const uint8_t *table = port == 1U ? p1 : p2;
    uint32_t count = port == 1U ? sizeof(p1) : sizeof(p2);
    uint32_t in = count, out = count;
    if (port != 1U && port != 2U) return ELAB_ERR_INVALID;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (table[i] == input_w) in = i;
        if (table[i] == output_w) out = i;
    }
    if (in == count || out == count) return ELAB_ERR_INVALID;
    return elab_ip5389h_update_bits(dev, port == 1U ? 0x07 : 0x21,
                                    0x3fU, (uint8_t)((in << 3) | out));
}
elab_err_t elab_ip5389h_set_trickle_current(elab_device_t *dev, uint32_t ma)
{
    if (ma < 100U || ma > 1600U || ma % 100U) return ELAB_ERR_INVALID;
    /* Clear current multiplier bits only; leave capacity multiplier intact. */
    return elab_ip5389h_update_bits(dev, 0x2d, 0xf3U,
                                    (uint8_t)(((ma / 100U) - 1U) << 4));
}
static elab_err_t ip_suspend(elab_device_t *dev)
{
    elab_ip5389h_t *c = (elab_ip5389h_t *)dev;
    elab_err_t ret;
    uint32_t sequence;
    if (osMutexAcquire(c->mutex, 0U) != osOK) return ELAB_ERR_BUSY;
    sequence = c->edge_sequence;
    ret = listen(c, true);
    if (ret == ELAB_OK && sequence != c->edge_sequence)
    {
        (void)listen(c, false);
        ret = ELAB_ERR_BUSY;
    }
    if (ret == ELAB_OK)
    {
        c->sleep_sequence = sequence;
        c->sleep_level = c->int_high;
        c->suspended = true;
    }
    (void)osMutexRelease(c->mutex);
    return ret;
}
static elab_err_t ip_resume(elab_device_t *dev)
{
    elab_ip5389h_t *c = (elab_ip5389h_t *)dev;
    elab_err_t ret = listen(c, false);
    if (ret == ELAB_OK) c->suspended = false;
    return ret; /* Never actively wake/configure the power IC on MCU resume. */
}
bool elab_ip5389h_prepare_sleep(const elab_ip5389h_t *c)
{
    bool high;
    if (!c->super.wakeup_enabled) return true;
    if (elab_gpio_pin_get_raw_spec(c->int_gpio, &high) != ELAB_OK) return false;
    return c->irq_armed && c->edge_sequence == c->sleep_sequence &&
           high == c->sleep_level;
}
elab_err_t elab_ip5389h_register(elab_ip5389h_t *c, const char *name,
                                elab_device_t *i2c, const elab_gpio_spec_t *irq,
                                const elab_ip5389h_config_t *config)
{
    static const osMutexAttr_t mutex_attr = { .name = "IP5389H",
                                             .attr_bits = osMutexPrioInherit };
    static const elab_device_pm_ops_t pm = { ip_suspend, ip_resume };
    elab_device_attr_t attr = { .name = name, .sole = false,
                               .type = ELAB_DEVICE_IP5389H };
    elab_err_t ret;
    if (!c || !name || !i2c || i2c->attr.type != ELAB_DEVICE_I2C || !irq || !config ||
        !config->init || !config->init_count || config->init_count > 32U ||
        config->wake_delay_ms < 100U || config->wake_delay_ms > 1000U ||
        !config->timeout_ms || config->timeout_ms > 1000U ||
        !config->retries || config->retries > 3U || elab_device_find(name))
        return ELAB_ERR_INVALID;
    for (uint32_t i = 0; i < config->init_count; ++i)
        if (!writable(config->init[i].reg) || !config->init[i].mask ||
            (config->init[i].value & ~config->init[i].mask)) return ELAB_ERR_INVALID;
    c->mutex = osMutexNew(&mutex_attr);
    if (!c->mutex) return ELAB_ERR_NO_MEMORY;
    c->i2c = i2c; c->int_gpio = irq; c->config = *config;
    c->super.ops = NULL; c->suspended = false; c->initialized = false;
    c->edge_sequence = 0U;
    c->status_read_count = 0U;
    c->io_error_count = 0U;
    c->irq_armed = false;
    c->int_high = false;
    c->last_error = ELAB_OK;
    elab_device_register(&c->super, &attr);
    elab_device_set_pm_ops(&c->super, &pm);
    ret = elab_device_add_dependency(&c->super, i2c);
    if (ret == ELAB_OK) ret = elab_device_add_dependency(&c->super, &irq->controller->super);
    elab_gpio_init_callback(&c->int_callback, int_edge, 1UL << irq->pin, c);
    if (ret == ELAB_OK) ret = elab_gpio_add_callback_spec(irq, &c->int_callback);
    if (ret == ELAB_OK) ret = listen(c, false);
    elab_device_pm_wakeup_set_capable(&c->super, config->wakeup_source);
    (void)elab_device_pm_wakeup_enable(&c->super, config->wakeup_source);
    return ret;
}
