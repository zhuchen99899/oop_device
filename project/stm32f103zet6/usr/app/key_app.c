/**
 * @file key_app.c
 * @author ZC (387646983@qq.com)
 * @brief 
 * @version 0.1
 * @date 2026-12-14
 * @note key_app 使用os_timer，attach button时，注意不要注册有阻塞的回调函数
 * 如果key处理耗时操作，需要单开任务，做事件传递。
 * 
 */
#include "key_app.h"
#include "board_button.h"
#include "elab/os/cmsis_os.h"
#include "led_app.h"

enum { KEY_POLL_MS = 5 };

enum
{
    KEY_APP_KEY0,
    KEY_APP_KEY1,
    KEY_APP_COUNT
};

typedef struct
{
    button_t *button[KEY_APP_COUNT];
    uint32_t pending_toggles[KEY_APP_COUNT];
} key_app_t;

typedef struct
{
    uint32_t frequency;
    uint32_t previous_tick;
    uint32_t remainder;
} key_timer_timing_t;

static key_app_t key_app;

static bool key_app_init(key_app_t *self)
{
    self->button[KEY_APP_KEY0] = board_button_find("key0");
    self->button[KEY_APP_KEY1] = board_button_find("key1");
    return self->button[KEY_APP_KEY0] != NULL && self->button[KEY_APP_KEY1] != NULL;
}

static void button_poll(key_app_t *self, uint32_t elapsed_ms)
{
    static const led_app_id_t key_led[KEY_APP_COUNT] = {
        [KEY_APP_KEY0] = LED_APP_LED0,
        [KEY_APP_KEY1] = LED_APP_LED1,
    };

    for (size_t i = 0; i < KEY_APP_COUNT; ++i)
    {
        button_t *button = self->button[i];
        button_update(button, elapsed_ms);
        uint32_t events = button_take_events(button);
        for (uint32_t event = BUTTON_EVENT_PRESS; event <= BUTTON_EVENT_LONG_PRESS_HOLD;
             event <<= 1)
        {
            if ((events & event) == 0)
                continue;

            switch ((button_event_t)event)
            {
            case BUTTON_EVENT_PRESS:
                if (self->pending_toggles[i] < UINT32_MAX)
                    ++self->pending_toggles[i];
                break;
            default:
                break;
            }
        }

        /* Retry on a later scan if the LED queue is busy or still starting. */
        if (self->pending_toggles[i] != 0 && led_app_toggle(key_led[i]))
            --self->pending_toggles[i];
    }
}

static void key_poll_timer_callback(void *argument)
{
    key_timer_timing_t *timing = argument;
    uint32_t now = osKernelGetTickCount();
    uint32_t elapsed_ticks = now - timing->previous_tick;
    if (elapsed_ticks == 0)
        return;

    uint64_t scaled = (uint64_t)elapsed_ticks * 1000 + timing->remainder;
    timing->previous_tick = now;
    timing->remainder = (uint32_t)(scaled % timing->frequency);
    button_poll(&key_app, (uint32_t)(scaled / timing->frequency));
}

bool key_app_start(void)
{
    static const osTimerAttr_t timer_attr = {.name = "key_poll"};
    static key_timer_timing_t timing;
    static osTimerId_t timer;
    static bool started;

    if (started)
        return true;
    const uint32_t frequency = osKernelGetTickFreq();
    if (frequency == 0 || !key_app_init(&key_app))
        return false;

    uint32_t poll_ticks = (uint32_t)(((uint64_t)frequency * KEY_POLL_MS + 999) / 1000);
    if (timer == NULL)
        timer = osTimerNew(key_poll_timer_callback, osTimerPeriodic, &timing, &timer_attr);
    if (timer == NULL)
        return false;

    timing = (key_timer_timing_t){
        .frequency = frequency,
        .previous_tick = osKernelGetTickCount(),
    };
    started = osTimerStart(timer, poll_ticks) == osOK;
    return started;
}
