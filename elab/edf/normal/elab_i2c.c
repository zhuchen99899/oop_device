#include "elab_i2c.h"
#include "../../common/elab_common.h"

static bool valid_device(elab_device_t *dev)
{
    return dev != NULL && dev->attr.type == ELAB_DEVICE_I2C &&
           ((elab_i2c_t *)dev)->bus != NULL;
}
elab_err_t elab_i2c_bus_register(elab_i2c_bus_t *bus, const char *name,
                                const elab_i2c_bus_ops_t *ops, void *data)
{
    static const osMutexAttr_t attr = { .name = "I2cBus",
                                       .attr_bits = osMutexPrioInherit };
    elab_device_attr_t dev_attr = { .name = name, .sole = false,
                                   .type = ELAB_DEVICE_I2C_BUS };
    if (!bus || !name || !ops || !ops->transfer || !ops->config ||
        elab_device_find(name)) return ELAB_ERR_INVALID;
    bus->mutex = osMutexNew(&attr);
    if (!bus->mutex) return ELAB_ERR_NO_MEMORY;
    bus->ops = ops;
    bus->config.clock = 0U;
    bus->config.addr_10bit = false;
    bus->super.ops = NULL;
    bus->super.user_data = data;
    elab_device_register(&bus->super, &dev_attr);
    return ELAB_OK;
}
elab_err_t elab_i2c_register(elab_i2c_t *dev, const char *name,
                            const char *bus_name, elab_i2c_config_t config)
{
    elab_device_t *bus = bus_name ? elab_device_find(bus_name) : NULL;
    elab_device_attr_t attr = { .name = name, .sole = true,
                               .type = ELAB_DEVICE_I2C };
    if (!dev || !name || !bus || bus->attr.type != ELAB_DEVICE_I2C_BUS ||
        !config.clock || config.addr_10bit || config.addr > 0x7fU ||
        elab_device_find(name)) return ELAB_ERR_INVALID;
    dev->bus = (elab_i2c_bus_t *)bus;
    dev->config = config;
    dev->super.ops = NULL;
    elab_device_register(&dev->super, &attr);
    return ELAB_OK;
}
int32_t elab_i2c_xfer_msgs(elab_device_t *dev, elab_i2c_msg_t *msgs,
                          uint32_t num, uint32_t timeout)
{
    elab_i2c_t *i2c = (elab_i2c_t *)dev;
    elab_i2c_bus_config_t config;
    uint32_t start, elapsed;
    int32_t ret;
    if (!valid_device(dev) || !msgs || !num || num > INT32_MAX ||
        !timeout || timeout == osWaitForever) return ELAB_ERR_INVALID;
    for (uint32_t i = 0; i < num; ++i)
        if (!msgs[i].buffer || !msgs[i].len) return ELAB_ERR_INVALID;
    start = osKernelGetTickCount();
    ret = elab_device_busy_acquire(&i2c->bus->super);
    if (ret != ELAB_OK) return ret;
    if (osMutexAcquire(i2c->bus->mutex, timeout) != osOK)
    {
        (void)elab_device_busy_release(&i2c->bus->super);
        return ELAB_ERR_TIMEOUT;
    }
    config.clock = i2c->config.clock;
    config.addr_10bit = i2c->config.addr_10bit;
    if (i2c->bus->config.clock != config.clock ||
        i2c->bus->config.addr_10bit != config.addr_10bit)
    {
        ret = i2c->bus->ops->config(i2c->bus, &config);
        if (ret != ELAB_OK) goto out;
        i2c->bus->config = config;
    }
    elapsed = osKernelGetTickCount() - start;
    if (elapsed >= timeout) ret = ELAB_ERR_TIMEOUT;
    else
    {
        ret = i2c->bus->ops->transfer(i2c->bus, i2c->config.addr,
                                     msgs, num, timeout - elapsed);
        if (ret >= 0 && ret != (int32_t)num) ret = ELAB_ERR_IO;
    }
out:
    (void)osMutexRelease(i2c->bus->mutex);
    (void)elab_device_busy_release(&i2c->bus->super);
    return ret;
}
elab_err_t elab_i2c_xfer(elab_device_t *dev, elab_i2c_msg_t msg, uint32_t timeout)
{
    int32_t ret = elab_i2c_xfer_msgs(dev, &msg, 1U, timeout);
    return ret == 1 ? ELAB_OK : (elab_err_t)ret;
}
elab_err_t elab_i2c_read_memory(elab_device_t *dev, uint8_t reg, uint8_t *data,
                               uint16_t size, uint32_t timeout)
{
    elab_i2c_msg_t msgs[2] = {
        { .write = true, .len = 1U, .buffer = &reg },
        { .write = false, .len = size, .buffer = data } };
    int32_t ret = elab_i2c_xfer_msgs(dev, msgs, 2U, timeout);
    return ret == 2 ? ELAB_OK : (elab_err_t)ret;
}
elab_err_t elab_i2c_write_memory(elab_device_t *dev, uint8_t reg, uint8_t *data,
                                uint16_t size, uint32_t timeout)
{
    elab_i2c_msg_t msg = {0};
    elab_err_t ret;
    if (!data || !size || size == UINT16_MAX) return ELAB_ERR_INVALID;
    msg.buffer = elab_malloc((uint32_t)size + 1U);
    if (!msg.buffer) return ELAB_ERR_NO_MEMORY;
    msg.write = true;
    msg.len = size + 1U;
    msg.buffer[0] = reg;
    memcpy(msg.buffer + 1, data, size);
    ret = elab_i2c_xfer(dev, msg, timeout);
    elab_free(msg.buffer);
    return ret;
}
elab_err_t elab_i2c_recover(elab_device_t *dev, uint32_t timeout)
{
    elab_i2c_t *i2c = (elab_i2c_t *)dev;
    uint32_t start, elapsed;
    elab_err_t ret;
    if (!valid_device(dev) || !timeout || timeout == osWaitForever)
        return ELAB_ERR_INVALID;
    if (!i2c->bus->ops->recover) return ELAB_ERR_INVALID;
    start = osKernelGetTickCount();
    ret = elab_device_busy_acquire(&i2c->bus->super);
    if (ret != ELAB_OK) return ret;
    if (osMutexAcquire(i2c->bus->mutex, timeout) != osOK)
    {
        (void)elab_device_busy_release(&i2c->bus->super);
        return ELAB_ERR_TIMEOUT;
    }
    elapsed = osKernelGetTickCount() - start;
    if (elapsed >= timeout) ret = ELAB_ERR_TIMEOUT;
    else ret = i2c->bus->ops->recover(i2c->bus, timeout - elapsed);
    (void)osMutexRelease(i2c->bus->mutex);
    (void)elab_device_busy_release(&i2c->bus->super);
    return ret;
}
