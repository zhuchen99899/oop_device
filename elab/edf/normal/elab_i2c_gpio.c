#include "elab_i2c_gpio.h"

#define I2C_GPIO_CLOCK_WAIT_GUARD       (1000000U)

/* Sample the wire even in open-drain output mode. elab_pin_get_status()
 * returns the cached output level in that mode. */
static elab_err_t pin_read(elab_pin_t *pin, bool *high)
{
    return pin->ops->get_status(pin, high);
}

static elab_err_t pin_write(elab_pin_t *pin, bool high)
{
    return pin->ops->set_status(pin, high);
}

static elab_err_t expired(elab_i2c_gpio_t *b)
{
    return osKernelGetTickCount() - b->start_tick >= b->budget ?
           ELAB_ERR_TIMEOUT : ELAB_OK;
}
static elab_err_t drive(elab_i2c_gpio_t *b, bool scl, bool high)
{
    elab_err_t ret = expired(b);
    if (ret == ELAB_OK)
        ret = pin_write(scl ? b->scl : b->sda, high);
    return ret;
}
static void pause_bit(elab_i2c_gpio_t *b) { b->delay_us(b->half_period_us); }
static elab_err_t high_clock(elab_i2c_gpio_t *b)
{
    bool high = false;
    elab_err_t ret = drive(b, true, true);
    uint32_t guard = I2C_GPIO_CLOCK_WAIT_GUARD;
    while (ret == ELAB_OK && !high && guard -- != 0U)
    {
        ret = expired(b);
        if (ret == ELAB_OK) ret = pin_read(b->scl, &high);
    }
    if ((ret == ELAB_OK) && !high)
    {
        ret = ELAB_ERR_TIMEOUT;
    }
    return ret;
}
static elab_err_t stop(elab_i2c_gpio_t *b)
{
    elab_err_t ret = drive(b, true, false);
    if (ret == ELAB_OK) ret = drive(b, false, false);
    pause_bit(b);
    if (ret == ELAB_OK) ret = high_clock(b);
    pause_bit(b);
    /* Always release both lines, even after an expired deadline. */
    (void)pin_write(b->sda, true);
    (void)pin_write(b->scl, true);
    pause_bit(b);
    return ret;
}
static elab_err_t start(elab_i2c_gpio_t *b)
{
    elab_err_t ret = drive(b, false, true);
    pause_bit(b);
    if (ret == ELAB_OK) ret = high_clock(b);
    pause_bit(b);
    if (ret == ELAB_OK) ret = drive(b, false, false);
    pause_bit(b);
    if (ret == ELAB_OK) ret = drive(b, true, false);
    return ret;
}
static elab_err_t put_bit(elab_i2c_gpio_t *b, bool bit)
{
    elab_err_t ret = drive(b, false, bit);
    pause_bit(b);
    if (ret == ELAB_OK) ret = high_clock(b);
    pause_bit(b);
    if (ret == ELAB_OK) ret = drive(b, true, false);
    return ret;
}
static elab_err_t get_bit(elab_i2c_gpio_t *b, bool *bit)
{
    elab_err_t ret = drive(b, false, true);
    pause_bit(b);
    if (ret == ELAB_OK) ret = high_clock(b);
    pause_bit(b);
    if (ret == ELAB_OK) ret = pin_read(b->sda, bit);
    if (ret == ELAB_OK) ret = drive(b, true, false);
    return ret;
}
static elab_err_t put_byte(elab_i2c_gpio_t *b, uint8_t byte)
{
    elab_err_t ret = ELAB_OK;
    bool nack = true;
    for (uint32_t bit = 0; bit < 8U && ret == ELAB_OK; ++bit)
    {
        ret = put_bit(b, (byte & 0x80U) != 0U);
        byte <<= 1;
    }
    if (ret == ELAB_OK) ret = get_bit(b, &nack);
    return ret != ELAB_OK ? ret : (nack ? ELAB_ERR_IO : ELAB_OK);
}
static elab_err_t get_byte(elab_i2c_gpio_t *b, uint8_t *byte, bool last)
{
    bool bit;
    elab_err_t ret = ELAB_OK;
    uint8_t value = 0;
    for (uint32_t i = 0; i < 8U && ret == ELAB_OK; ++i)
    {
        ret = get_bit(b, &bit);
        if (ret == ELAB_OK) value = (uint8_t)((value << 1) | (bit ? 1U : 0U));
    }
    if (ret == ELAB_OK) ret = put_bit(b, last);
    if (ret == ELAB_OK) *byte = value;
    return ret;
}
static elab_err_t recover_locked(elab_i2c_gpio_t *b)
{
    bool high = false;
    elab_err_t ret = drive(b, false, true);
    for (uint32_t i = 0; i < 9U && ret == ELAB_OK; ++i)
    {
        ret = drive(b, true, false);
        pause_bit(b);
        if (ret == ELAB_OK) ret = high_clock(b);
        pause_bit(b);
    }
    if (ret == ELAB_OK) ret = stop(b);
    else (void)stop(b);
    if (ret == ELAB_OK) ret = pin_read(b->sda, &high);
    return ret != ELAB_OK ? ret : (high ? ELAB_OK : ELAB_ERR_BUS);
}
static elab_err_t soft_recover(elab_i2c_bus_t *bus, uint32_t timeout)
{
    elab_i2c_gpio_t *b = (elab_i2c_gpio_t *)bus;
    b->start_tick = osKernelGetTickCount(); b->budget = timeout;
    return recover_locked(b);
}
static int32_t soft_transfer(elab_i2c_bus_t *bus, uint16_t addr,
                              elab_i2c_msg_t *msgs, uint32_t num, uint32_t timeout)
{
    elab_i2c_gpio_t *b = (elab_i2c_gpio_t *)bus;
    elab_err_t ret;
    bool idle = false;
    elab_i2c_gpio_phase_t phase = ELAB_I2C_GPIO_IDLE;
    b->start_tick = osKernelGetTickCount(); b->budget = timeout;
    ret = drive(b, false, true);
    if (ret == ELAB_OK) ret = high_clock(b);
    if (ret == ELAB_OK) ret = pin_read(b->sda, &idle);
    if (ret == ELAB_OK && !idle) ret = recover_locked(b);
    for (uint32_t m = 0; m < num && ret == ELAB_OK; ++m)
    {
        phase = ELAB_I2C_GPIO_START;
        ret = start(b);
        if (ret == ELAB_OK)
        {
            phase = msgs[m].write ? ELAB_I2C_GPIO_WRITE_ADDRESS : ELAB_I2C_GPIO_READ_ADDRESS;
            ret = put_byte(b, (uint8_t)((addr << 1) | (msgs[m].write ? 0U : 1U)));
        }
        if (ret == ELAB_OK && msgs[m].address_delay_us)
        {
            b->delay_us(msgs[m].address_delay_us);
            ret = expired(b);
        }
        for (uint32_t i = 0; i < msgs[m].len && ret == ELAB_OK; ++i)
        {
            phase = msgs[m].write ? ELAB_I2C_GPIO_WRITE_DATA : ELAB_I2C_GPIO_READ_DATA;
            ret = msgs[m].write ? put_byte(b, msgs[m].buffer[i]) :
                  get_byte(b, &msgs[m].buffer[i], i + 1U == msgs[m].len);
            if (ret == ELAB_OK && i + 1U < msgs[m].len && msgs[m].byte_delay_us)
            {
                b->delay_us(msgs[m].byte_delay_us);
                ret = expired(b);
            }
        }
    }
    {
        elab_err_t stop_ret = stop(b);
        if (ret == ELAB_OK)
        {
            ret = stop_ret;
            phase = ELAB_I2C_GPIO_STOP;
        }
    }
    b->failed_phase = ret == ELAB_OK ? ELAB_I2C_GPIO_IDLE : phase;
    return ret == ELAB_OK ? (int32_t)num : (int32_t)ret;
}
static elab_err_t soft_config(elab_i2c_bus_t *bus, const elab_i2c_bus_config_t *c)
{
    elab_i2c_gpio_t *b = (elab_i2c_gpio_t *)bus;
    if (!c || c->addr_10bit || c->clock < 1000U || c->clock > 200000U)
        return ELAB_ERR_INVALID;
    b->half_period_us = (500000U + c->clock - 1U) / c->clock;
    return ELAB_OK;
}
static elab_err_t configure_open_drain(elab_pin_t *pin)
{
    /* Set the output latch high before switching the pin to open drain. */
    elab_err_t ret = pin_write(pin, true);
    if (ret == ELAB_OK)
    {
        ret = pin->ops->set_mode(pin, PIN_MODE_OUTPUT_OD);
    }
    if (ret == ELAB_OK)
    {
        pin->mode = PIN_MODE_OUTPUT_OD;
        pin->status = true;
    }
    return ret;
}

static elab_err_t configure_input(elab_pin_t *pin)
{
    elab_err_t ret = pin->ops->set_mode(pin, PIN_MODE_INPUT);

    if (ret == ELAB_OK)
    {
        pin->mode = PIN_MODE_INPUT;
    }
    return ret;
}

static elab_err_t gpio_bus_suspend(elab_device_t *device)
{
    elab_i2c_gpio_t *bus = device->user_data;
    elab_err_t ret = configure_input(bus->scl);

    if (ret == ELAB_OK)
    {
        ret = configure_input(bus->sda);
        if (ret != ELAB_OK)
        {
            (void)configure_open_drain(bus->scl);
        }
    }
    return ret;
}

static elab_err_t gpio_bus_resume(elab_device_t *device)
{
    elab_i2c_gpio_t *bus = device->user_data;
    elab_err_t ret = bus->scl->ops->init(bus->scl);

    if (ret == ELAB_OK) ret = bus->sda->ops->init(bus->sda);
    if (ret == ELAB_OK) ret = configure_open_drain(bus->scl);
    if (ret == ELAB_OK)
    {
        ret = configure_open_drain(bus->sda);
        if (ret != ELAB_OK)
        {
            (void)configure_input(bus->scl);
        }
    }
    return ret;
}

elab_err_t elab_i2c_gpio_register(elab_i2c_gpio_t *b, const char *name,
                                 elab_pin_t *scl, elab_pin_t *sda,
                                 void (*delay_us)(uint32_t))
{
    static const elab_i2c_bus_ops_t ops = { soft_transfer, soft_config, soft_recover };
    static const elab_dev_ops_t device_ops =
    {
        .suspend = gpio_bus_suspend,
        .resume = gpio_bus_resume,
    };
    elab_err_t ret;

    if (!b || !name || !scl || !sda || scl == sda || !delay_us ||
        scl->super.attr.type != ELAB_DEVICE_PIN ||
        sda->super.attr.type != ELAB_DEVICE_PIN)
    {
        return ELAB_ERR_INVALID;
    }

    ret = configure_open_drain(scl);
    if (ret == ELAB_OK) ret = configure_open_drain(sda);
    if (ret != ELAB_OK) return ret;
    b->scl = scl;
    b->sda = sda;
    b->delay_us = delay_us;
    b->half_period_us = 5U;
    ret = elab_i2c_bus_register(&b->bus, name, &ops, b);
    if (ret == ELAB_OK)
    {
        b->bus.super.ops = &device_ops;
    }
    return ret;
}
