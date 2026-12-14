#ifndef ELAB_I2C_GPIO_H
#define ELAB_I2C_GPIO_H
#include "elab_i2c.h"
#include "elab_pin.h"
typedef enum
{
    ELAB_I2C_GPIO_IDLE,
    ELAB_I2C_GPIO_START,
    ELAB_I2C_GPIO_WRITE_ADDRESS,
    ELAB_I2C_GPIO_READ_ADDRESS,
    ELAB_I2C_GPIO_WRITE_DATA,
    ELAB_I2C_GPIO_READ_DATA,
    ELAB_I2C_GPIO_STOP,
} elab_i2c_gpio_phase_t;

typedef struct elab_i2c_gpio
{
    elab_i2c_bus_t bus;
    elab_pin_t *scl;
    elab_pin_t *sda;
    void (*delay_us)(uint32_t us);
    uint32_t half_period_us;
    uint32_t start_tick;
    uint32_t budget;
    elab_i2c_gpio_phase_t failed_phase;
} elab_i2c_gpio_t;
/* Single master, external pull-ups required. No IRQ masking or heap use. */
elab_err_t elab_i2c_gpio_register(elab_i2c_gpio_t *, const char *name,
                                 elab_pin_t *scl,
                                 elab_pin_t *sda,
                                 void (*delay_us)(uint32_t));
#endif
