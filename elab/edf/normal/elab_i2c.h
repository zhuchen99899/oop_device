/* eLab I2C: synchronous, bounded, atomic multi-message transactions. */
#ifndef ELAB_I2C_H
#define ELAB_I2C_H
#include "../elab_device.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct elab_i2c_msg
{
    bool write;
    uint16_t len;
    uint8_t *buffer;
    /* Optional slave-specific minimum gaps, zero for standard I2C. Backend
     * must honor these or return ELAB_ERR_INVALID (never silently ignore). */
    uint16_t address_delay_us;
    uint16_t byte_delay_us;
} elab_i2c_msg_t;
typedef struct elab_i2c_bus_config
{
    uint32_t clock;
    bool addr_10bit;
} elab_i2c_bus_config_t;
typedef struct elab_i2c_config
{
    uint32_t clock;
    bool addr_10bit;
    uint16_t addr;                 /* Unshifted 7-bit address, e.g. 0x75. */
} elab_i2c_config_t;
struct elab_i2c_bus;
typedef struct elab_i2c_bus_ops
{
    /* Blocking: START, repeated START between messages, final read NACK,
     * STOP on completion/error. No retained buffers or in-flight work.
     * Return message count or negative elab_err_t. Timeout is RTOS ticks. */
    int32_t (*transfer)(struct elab_i2c_bus *, uint16_t addr,
                        elab_i2c_msg_t *msgs, uint32_t num, uint32_t timeout);
    elab_err_t (*config)(struct elab_i2c_bus *, const elab_i2c_bus_config_t *);
    elab_err_t (*recover)(struct elab_i2c_bus *, uint32_t timeout);
} elab_i2c_bus_ops_t;
typedef struct elab_i2c_bus
{
    elab_device_t super;
    const elab_i2c_bus_ops_t *ops;
    osMutexId_t mutex;
    elab_i2c_bus_config_t config;
} elab_i2c_bus_t;
typedef struct elab_i2c
{
    elab_device_t super;
    elab_i2c_bus_t *bus;
    elab_i2c_config_t config;
} elab_i2c_t;
elab_err_t elab_i2c_bus_register(elab_i2c_bus_t *, const char *name,
                                const elab_i2c_bus_ops_t *, void *user_data);
elab_err_t elab_i2c_register(elab_i2c_t *, const char *name,
                            const char *bus_name, elab_i2c_config_t config);
/* Thread context only. Finite nonzero timeout includes mutex + config + I/O.
 * xfer_msgs returns num or a negative error. Other I/O returns ELAB_OK/error.
 * Ten-bit addressing is explicitly unsupported. */
int32_t elab_i2c_xfer_msgs(elab_device_t *, elab_i2c_msg_t *, uint32_t num,
                          uint32_t timeout);
elab_err_t elab_i2c_xfer(elab_device_t *, elab_i2c_msg_t, uint32_t timeout);
elab_err_t elab_i2c_read_memory(elab_device_t *, uint8_t reg, uint8_t *data,
                               uint16_t size, uint32_t timeout);
elab_err_t elab_i2c_write_memory(elab_device_t *, uint8_t reg, uint8_t *data,
                                uint16_t size, uint32_t timeout);
elab_err_t elab_i2c_recover(elab_device_t *, uint32_t timeout);
#ifdef __cplusplus
}
#endif
#endif
