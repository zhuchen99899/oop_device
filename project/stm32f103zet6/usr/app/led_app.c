#include "led_app.h"
#include "board_led.h"
#include "bsp/cmsis_queue_storage.h"

enum { LED_POLL_MS = 10, LED_QUEUE_DEPTH = 2 };

typedef struct
{
    led_t *leds[LED_APP_COUNT];
    osMessageQueueId_t volatile commands; /* Published once by the LED task. */
} led_app_t;

typedef struct
{
    uint32_t frequency;
    uint32_t poll_ticks;
    uint32_t previous_tick;
    uint32_t remainder;
} led_task_timing_t;

static led_app_t app;

static void led_poll(led_app_t *self, led_task_timing_t *timing)
{
    uint32_t now = osKernelGetTickCount();
    uint64_t scaled = (uint64_t)(uint32_t)(now - timing->previous_tick) * 1000
                       + timing->remainder;
    uint32_t elapsed = (uint32_t)(scaled / timing->frequency);
    unsigned int i;
    timing->remainder = (uint32_t)(scaled % timing->frequency);
    timing->previous_tick = now;
    for (i = 0; i < LED_APP_COUNT; ++i)
        led_update(self->leds[i], elapsed);
}

static bool led_app_init(led_app_t *self)
{
    static cmsis_queue_control_t queue_control;
    static led_app_command_t queue_storage[LED_QUEUE_DEPTH];
    static const osMessageQueueAttr_t queue_attr = {
        .name = "led_commands",
        .cb_mem = &queue_control,
        .cb_size = sizeof(queue_control),
        .mq_mem = queue_storage,
        .mq_size = sizeof(queue_storage),
    };

    self->leds[LED_APP_LED0] = board_led_find("led0");
    self->leds[LED_APP_LED1] = board_led_find("led1");
    if (self->leds[LED_APP_LED0] == NULL || self->leds[LED_APP_LED1] == NULL)
        return false;

    self->commands = osMessageQueueNew(LED_QUEUE_DEPTH, sizeof(queue_storage[0]),
                                      &queue_attr);
    return self->commands != NULL;
}

void led_app_entry(void *argument)
{
    (void)argument;
    uint32_t frequency = osKernelGetTickFreq();

    if (frequency == 0 || !led_app_init(&app))
    {
        EKIT_ASSERT(false);
        osThreadExit();
    }

    led_task_timing_t timing = {
        .frequency = frequency,
        .poll_ticks = (uint32_t)(((uint64_t)frequency * LED_POLL_MS + 999) / 1000),
        .previous_tick = osKernelGetTickCount(),
    };
    for (;;)
    {
        led_app_command_t command;
        osStatus_t result = osMessageQueueGet(app.commands, &command, NULL,
                                              timing.poll_ticks);
        /* Account for old mode time before a command starts a new mode. */
        led_poll(&app, &timing);
        if (result == osOK)
        {
            led_t *led = app.leds[command.id];
            switch (command.cmd)
            {
            case LED_APP_CMD_SET: led_set(led, command.args.state); break;
            case LED_APP_CMD_TOGGLE: led_toggle(led); break;
            case LED_APP_CMD_BLINK:
                (void)led_blink(led, command.args.blink.on_ms, command.args.blink.off_ms);
                break;
            case LED_APP_CMD_VALUE: led_set_value(led, command.args.value); break;
            default: EKIT_ASSERT(false); break;
            }
        }
        else
        {
            EKIT_ASSERT(result == osErrorTimeout || result == osErrorResource);
        }
    }
}

bool led_app_post(const led_app_command_t *command)
{
    osMessageQueueId_t commands = app.commands;
    if (command == NULL || (unsigned int)command->id >= LED_APP_COUNT ||
        commands == NULL)
        return false;

    switch (command->cmd)
    {
    case LED_APP_CMD_SET:
    case LED_APP_CMD_TOGGLE:
    case LED_APP_CMD_VALUE:
        break;
    case LED_APP_CMD_BLINK:
        if (command->args.blink.on_ms == 0 || command->args.blink.off_ms == 0)
            return false;
        break;
    default:
        return false;
    }

    return osMessageQueuePut(commands, command, 0, 0) == osOK;
}

bool led_app_set(led_app_id_t id, bool state)
{
    const led_app_command_t command = {
        .cmd = LED_APP_CMD_SET, .id = id, .args = {.state = state},
    };
    return led_app_post(&command);
}

bool led_app_toggle(led_app_id_t id)
{
    const led_app_command_t command = {.cmd = LED_APP_CMD_TOGGLE, .id = id};
    return led_app_post(&command);
}

bool led_app_blink(led_app_id_t id, uint32_t on_ms, uint32_t off_ms)
{
    const led_app_command_t command = {
        .cmd = LED_APP_CMD_BLINK, .id = id, .args = {.blink = {on_ms, off_ms}},
    };
    return led_app_post(&command);
}

bool led_app_set_value(led_app_id_t id, uint8_t value)
{
    const led_app_command_t command = {
        .cmd = LED_APP_CMD_VALUE, .id = id, .args = {.value = value},
    };
    return led_app_post(&command);
}
