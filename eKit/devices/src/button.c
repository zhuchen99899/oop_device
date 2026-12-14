/**
 * @file button.c
 * @author ZC (387646983@qq.com)
 * @brief 
 * @version 0.1
 * @date 2026-12-13
 * 
 * 
 */

#include "button.h"

static uint32_t add_saturated(uint32_t value, uint32_t elapsed)
{
    return elapsed > UINT32_MAX - value ? UINT32_MAX : value + elapsed;
}

bool button_init(button_t *self, const button_ops_t *ops, void *context,
                 const button_config_t *config)
{
    button_config_t settings = {20, 1000, 300, 100}; //默认消抖
    bool sample;
    if (self == NULL || ops == NULL || ops->button_read == NULL)
        return false;
    if (config != NULL)
        settings = *config;
    if (settings.long_press_ms == 0)
        return false;

    sample = ops->button_read(context);
    self->ops = ops;
    self->context = context;
    self->config = settings;
    self->events = 0;
    self->candidate_ms = 0;
    self->held_ms = 0;
    self->click_elapsed_ms = 0;
    self->hold_elapsed_ms = 0;
    self->repeat_elapsed_ms = 0;
    self->repeat_count = 0;
    self->candidate = sample;
    self->pressed = false;
    self->long_reported = false;
    self->click_pending = false;
    self->second_press = false;
    self->repeat_pending = false;
    for (size_t i = 0; i < BUTTON_EVENT_COUNT; ++i)
    {
        self->handlers[i].callback = NULL;
        self->handlers[i].context = NULL;
    }
    return true;
}

bool button_attach(button_t *self, button_event_t event,
                   button_callback_t callback, void *context)
{
    uint32_t mask = (uint32_t)event;
    if (self == NULL || mask == 0 || mask > BUTTON_EVENT_LONG_PRESS_HOLD ||
        (mask & (mask - 1)) != 0)
        return false;
    button_assert_valid(self);

    size_t index = 0;
    while (mask > 1)
    {
        mask >>= 1;
        ++index;
    }

    self->handlers[index].callback = callback;
    self->handlers[index].context = context;
    return true;
}

static uint32_t update_long_press(button_t *self, uint32_t elapsed_ms)
{
    uint32_t events = 0;
    uint64_t hold_delta = elapsed_ms;
    if (!self->pressed)
        return 0;

    if (!self->long_reported)
    {
        uint64_t held = (uint64_t)self->held_ms + elapsed_ms;
        if (held < self->config.long_press_ms)
        {
            self->held_ms = (uint32_t)held;
            return 0;
        }
        self->held_ms = self->config.long_press_ms;
        hold_delta = held - self->config.long_press_ms;
        self->long_reported = true;
        self->repeat_pending = false;
        events |= BUTTON_EVENT_LONG_PRESS_START;
        if (self->second_press)
        {
            /* A short click followed by a long hold is not a double. */
            events |= BUTTON_EVENT_CLICK;
            self->click_pending = false;
            self->second_press = false;
        }
    }

    if (self->config.long_press_hold_ms != 0)
    {
        uint64_t phase = self->hold_elapsed_ms + hold_delta;
        if (phase >= self->config.long_press_hold_ms)
            events |= BUTTON_EVENT_LONG_PRESS_HOLD;
        self->hold_elapsed_ms = (uint32_t)(phase % self->config.long_press_hold_ms);
    }
    return events;
}

static uint32_t button_sample(button_t *self, uint32_t elapsed_ms)
{
    uint32_t events = 0;
    bool sample = self->ops->button_read(self->context);

    if (self->repeat_pending && !self->pressed)
    {
        self->repeat_elapsed_ms = add_saturated(self->repeat_elapsed_ms, elapsed_ms);
        if (self->repeat_elapsed_ms >= self->config.double_click_ms)
            self->repeat_pending = false;
    }

    /* Expiry wins if a debounced second press lands exactly at the deadline.
     * Once the second press is accepted, wait for its short/long outcome.
     */
    if (self->click_pending && !self->second_press)
    {
        self->click_elapsed_ms = add_saturated(self->click_elapsed_ms, elapsed_ms);
        if (self->click_elapsed_ms >= self->config.double_click_ms)
        {
            events |= BUTTON_EVENT_CLICK;
            self->click_pending = false;
        }
    }

    /* Count the duration of the already debounced pressed state, including
     * release debounce. Resolve long press before release at the same tick.
     */
    events |= update_long_press(self, elapsed_ms);

    if (sample != self->candidate)
    {
        self->candidate = sample;
        self->candidate_ms = 0;
    }
    else if (self->candidate != self->pressed)
    {
        self->candidate_ms = add_saturated(self->candidate_ms, elapsed_ms);
    }

    if (self->candidate == self->pressed
        || self->candidate_ms < self->config.debounce_ms)
        return events;

    self->pressed = self->candidate;
    self->candidate_ms = 0;
    if (self->pressed)
    {
        self->held_ms = 0;
        self->hold_elapsed_ms = 0;
        self->long_reported = false;
        self->second_press = self->click_pending;
        events |= BUTTON_EVENT_PRESS;
        if (self->repeat_pending)
        {
            self->repeat_count = add_saturated(self->repeat_count, 1);
            events |= BUTTON_EVENT_REPEAT;
        }
        else
        {
            self->repeat_count = 1;
        }
        self->repeat_pending = false;
    }
    else
    {
        events |= BUTTON_EVENT_RELEASE;
        if (!self->long_reported)
        {
            self->repeat_pending = self->config.double_click_ms != 0;
            self->repeat_elapsed_ms = 0;
            if (self->second_press)
            {
                events |= BUTTON_EVENT_DOUBLE_CLICK;
                self->click_pending = false;
                self->second_press = false;
            }
            else if (self->config.double_click_ms != 0)
            {
                self->click_pending = true;
                self->click_elapsed_ms = 0;
            }
            else
            {
                events |= BUTTON_EVENT_CLICK;
            }
        }
        self->held_ms = 0;
    }
    return events;
}

void button_update(button_t *self, uint32_t elapsed_ms)
{
    button_assert_valid(self);
    EKIT_ASSERT(self->config.long_press_ms != 0);

    uint32_t events = button_sample(self, elapsed_ms);
    self->events |= events;
    if (events == 0)
        return;

    for (size_t i = 0; i < BUTTON_EVENT_COUNT; ++i)
    {
        uint32_t event = 1u << i;
        button_callback_t callback = self->handlers[i].callback;
        if ((events & event) != 0 && callback != NULL)
            callback(self, (button_event_t)event, self->handlers[i].context);
    }
}
