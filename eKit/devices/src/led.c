/**
 * @file led.c
 * @author ZC (387646983@qq.com)
 * @brief 
 * @version 0.1
 * @date 2026-12-13
 * @note led组件，支持LED_BLINK 模式，LED_VALUE 模式，LED_STEADY 模式
 * 推荐一个任务/timer/workqueue来调用led_update()函数，传入经过的时间，来更新LED状态，
 * 其他任务通过消息队列发送开关、闪烁、数值模式等命令
 * 
 */

#include "led.h"
#include <stddef.h>

enum { LONG_MS = 2000, SHORT_MS = 500, OFF_MS = 500, GROUP_GAP_MS = 2000 };

bool led_blink(led_t *self, uint32_t on_ms, uint32_t off_ms)
{
    led_assert_valid(self);
    if (on_ms == 0 || off_ms == 0)
        return false;
    self->on_ms = on_ms;
    self->off_ms = off_ms;
    self->phase_ms = 0;
    self->mode = LED_BLINK;
    led_apply(self, true);
    return true;
}

void led_set_value(led_t *self, uint8_t value)
{
    led_assert_valid(self);
    self->value = value;
    self->phase_ms = 0;
    self->mode = LED_VALUE;
    led_apply(self, true);
}

void led_update(led_t *self, uint32_t elapsed_ms)
{
    uint64_t cycle;
    bool state;
    led_assert_valid(self);
    EKIT_ASSERT(self->mode <= LED_VALUE);
    if (self->mode == LED_STEADY)  //独立控制模式
        return;

    if (self->mode == LED_BLINK)  //blinky 模式
    {
        EKIT_ASSERT(self->on_ms != 0 && self->off_ms != 0);
        cycle = (uint64_t)self->on_ms + self->off_ms;
        self->phase_ms = (self->phase_ms + elapsed_ms) % cycle;
        state = self->phase_ms < self->on_ms;
    }
    else                                     //value 模式 (长短闪烁)
    {
        cycle = LONG_MS + (uint64_t)self->value * (SHORT_MS + OFF_MS)
                + GROUP_GAP_MS;
        self->phase_ms = (self->phase_ms + elapsed_ms) % cycle;
        state = self->phase_ms < LONG_MS;
        if (!state && self->value != 0 && self->phase_ms >= LONG_MS + OFF_MS)
        {
            uint64_t short_phase = self->phase_ms - LONG_MS - OFF_MS;
            state = short_phase / (SHORT_MS + OFF_MS) < self->value
                    && short_phase % (SHORT_MS + OFF_MS) < SHORT_MS;
        }
    }
    if (state != self->state)
        led_apply(self, state);
}

bool led_init(led_t *self, const led_ops_t *ops, void *context)
{
    if (self == NULL || ops == NULL || ops->led_set == NULL)
    {
        return false;
    }

    self->ops = ops;
    self->context = context;
    self->value = 0;
    self->on_ms = 0;
    self->off_ms = 0;
    led_off(self);
    return true;
}
