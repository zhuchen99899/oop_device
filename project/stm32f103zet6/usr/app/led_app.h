#ifndef APP_LED_APP_H
#define APP_LED_APP_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    LED_APP_LED0 = 0,
    LED_APP_LED1,
    LED_APP_COUNT
} led_app_id_t;

typedef enum
{
    LED_APP_CMD_SET = 1,
    LED_APP_CMD_TOGGLE,
    LED_APP_CMD_BLINK,
    LED_APP_CMD_VALUE
} led_app_cmd_t;

typedef struct
{
    led_app_cmd_t cmd;
    led_app_id_t id;
    union
    {
        bool state; /* SET */
        struct
        {
            uint32_t on_ms;
            uint32_t off_ms;
        } blink; /* BLINK: both durations must be nonzero */
        uint8_t value; /* VALUE: short flashes per group */
    } args; /* TOGGLE uses no arguments. */
} led_app_command_t;

/* RTOS thread entry. Create one instance after the RTOS and board LEDs are ready. */
void led_app_entry(void *argument);

/* Task context only. Copies the command into the queue without waiting.
 * true means queued. false means invalid command, app unready, or queue full.
 */
bool led_app_post(const led_app_command_t *command);

/* Convenience functions with the same queue and return contract. */
bool led_app_set(led_app_id_t id, bool state);
bool led_app_toggle(led_app_id_t id);
bool led_app_blink(led_app_id_t id, uint32_t on_ms, uint32_t off_ms);
bool led_app_set_value(led_app_id_t id, uint8_t value);

#endif
