/* IP5389H register interface. Register profile must match fitted IC firmware. */
#ifndef LAB_IP5389H_H
#define LAB_IP5389H_H
#include "../elab_device_def.h"
#include "../normal/elab_i2c.h"
#include "../normal/elab_gpio.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct elab_ip5389h_reg_setting
{
    uint8_t reg, mask, value;
} elab_ip5389h_reg_setting_t;
typedef struct elab_ip5389h_config
{
    const elab_ip5389h_reg_setting_t *init;
    uint16_t init_count;
    uint16_t wake_delay_ms;
    uint16_t timeout_ms;
    uint8_t retries;
    bool wakeup_source;
} elab_ip5389h_config_t;
typedef enum elab_ip5389h_charge_stage
{
    ELAB_IP5389H_STANDBY = 0,
    ELAB_IP5389H_TRICKLE = 1,
    ELAB_IP5389H_CONSTANT_CURRENT = 2,
    ELAB_IP5389H_CONSTANT_VOLTAGE = 3,
    ELAB_IP5389H_WAITING = 4,
    ELAB_IP5389H_FULL = 5,
    ELAB_IP5389H_CHARGE_TIMEOUT = 6,
    ELAB_IP5389H_UNKNOWN = 7,
} elab_ip5389h_charge_stage_t;
typedef struct elab_ip5389h_status
{
    uint32_t sampled_tick;
    uint8_t soc_percent;
    uint8_t raw31, raw32, raw33, raw38;
    elab_ip5389h_charge_stage_t stage;
    bool input_present, charging, full, discharging;
    bool input_overvoltage, system_overcurrent, system_short_circuit;
} elab_ip5389h_status_t;
typedef struct elab_ip5389h_measurements
{
    uint32_t sampled_tick;
    uint32_t battery_mv, system_mv;
    uint32_t input_ma, battery_ma, system_ma;
    uint32_t vout1_ma, vout2_ma, vbus1_ma, vbus2_ma;
    uint32_t system_mw;
} elab_ip5389h_measurements_t;
typedef struct elab_ip5389h
{
    elab_device_t super;
    elab_device_t *i2c;
    const elab_gpio_spec_t *int_gpio;
    elab_ip5389h_config_t config;
    elab_gpio_callback_t int_callback;
    osMutexId_t mutex;
    volatile uint32_t edge_sequence, rise_tick;
    volatile uint32_t status_read_count;
    volatile uint32_t io_error_count;
    volatile bool int_high;
    volatile bool irq_armed;
    bool suspended, initialized;
    uint32_t sleep_sequence;
    bool sleep_level;
    elab_err_t last_error;
} elab_ip5389h_t;

elab_err_t elab_ip5389h_register(elab_ip5389h_t *, const char *name,
                                elab_device_t *i2c, const elab_gpio_spec_t *irq,
                                const elab_ip5389h_config_t *config);
/* Thread context; each session temporarily holds INT high (inhibits IC sleep),
 * waits the configured >=100 ms, and releases it on ALL success/error paths.
 * No MCU interrupts are masked. Bus I/O is single-register only, never burst.
 * Reads may retry; writes are not blindly replayed after ambiguous failure. */
elab_err_t elab_ip5389h_initialize(elab_device_t *);
elab_err_t elab_ip5389h_read_reg(elab_device_t *, uint8_t reg, uint8_t *value);
elab_err_t elab_ip5389h_write_reg(elab_device_t *, uint8_t reg, uint8_t value);
elab_err_t elab_ip5389h_update_bits(elab_device_t *, uint8_t reg,
                                   uint8_t mask, uint8_t value);
/* Outputs are committed only after every read succeeds. Sequential samples,
 * not a hardware-latched snapshot. Current values are unsigned magnitudes. */
elab_err_t elab_ip5389h_read_status(elab_device_t *, elab_ip5389h_status_t *);
elab_err_t elab_ip5389h_read_measurements(elab_device_t *, elab_ip5389h_measurements_t *);
elab_err_t elab_ip5389h_set_enabled(elab_device_t *, bool charging, bool output);
elab_err_t elab_ip5389h_set_charge_voltage(elab_device_t *, uint32_t cell_mv);
elab_err_t elab_ip5389h_set_low_voltage(elab_device_t *, uint32_t cell_mv);
elab_err_t elab_ip5389h_set_port_power(elab_device_t *, uint8_t port,
                                      uint32_t input_w, uint32_t output_w);
elab_err_t elab_ip5389h_set_trickle_current(elab_device_t *, uint32_t ma);
/* Use from the final IRQ-masked WFI check, after device PM suspend. */
bool elab_ip5389h_prepare_sleep(const elab_ip5389h_t *);
#ifdef __cplusplus
}
#endif
#endif
