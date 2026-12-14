#include "elab_button.h"
#include "../elab_device_def.h"
#include "elab_assert.h"
#include "elab_log.h"

#define BUTTON_EVENT_CAPACITY 3U

ELAB_TAG("Button");

static void publish_events(elab_button_t *me, const ButtonEventData *events,
                           size_t count)
{
    static const uint8_t event_ids[BTN_EVENT_COUNT] =
    {
        [BTN_PRESS_DOWN] = ELAB_BUTTON_EVT_PRESSED,
        [BTN_PRESS_UP] = ELAB_BUTTON_EVT_RELEASE,
        [BTN_PRESS_REPEAT] = ELAB_BUTTON_EVT_NONE,
        [BTN_SINGLE_CLICK] = ELAB_BUTTON_EVT_CLICK,
        [BTN_DOUBLE_CLICK] = ELAB_BUTTON_EVT_DOUBLE_CLICK,
        [BTN_LONG_PRESS_START] = ELAB_BUTTON_EVT_LONGPRESS,
        [BTN_LONG_PRESS_HOLD] = ELAB_BUTTON_EVT_NONE,
        [BTN_LONG_PRESS_RELEASE] = ELAB_BUTTON_EVT_LONG_RELEASE,
    };

    for (size_t i = 0U; i < count; ++i)
    {
        uint8_t event = event_ids[events[i].type];
        if ((me->cb != NULL) && (event != ELAB_BUTTON_EVT_NONE))
        {
            me->cb(me, event);
        }
    }
}

void elab_button_register(elab_button_t *me, const char *name,
                          const elab_button_ops_t *ops, void *user_data,
                          const elab_button_timing_t *timing)
{
    elab_device_attr_t attr = {.name = name, .sole = true,
                             .type = ELAB_DEVICE_BUTTON};

    me->ops = ops;
    me->cb = NULL;
    me->super.ops = NULL;
    me->super.user_data = user_data;
    me->armed = false;
    /* Start the release debounce at the first inactive sample. */
    me->sampled_pressed = true;
    me->sample_changed_ms = 0U;
    me->poll_count = 0U;
    me->last_poll_log_ms = 0U;
    me->timing = *timing;
    button_init(&me->gesture, timing->long_press_ms, timing->double_click_ms,
                false, 0U);
    elab_device_register(&me->super, &attr);
}

void elab_button_unregister(elab_button_t *me)
{
    elab_device_unregister(&me->super);
}

void elab_button_wait_for_release(elab_button_t *me)
{
    button_reset(&me->gesture, false, 0U);
    me->armed = false;
    me->sampled_pressed = true;
}

void elab_button_arm(elab_button_t *me, uint32_t now_ms)
{
    /* 从下次采样开始消抖，允许识别已拉低的唤醒按键。 */
    button_reset(&me->gesture, false, now_ms);
    me->sampled_pressed = false;
    me->sample_changed_ms = now_ms;
    me->armed = true;
}

bool elab_button_has_stable_release(const elab_button_t *me, uint32_t now_ms)
{
    return !me->sampled_pressed &&
           (now_ms - me->sample_changed_ms) >= me->timing.debounce_ms;
}

bool elab_button_is_pressed(elab_device_t *me)
{
    elab_button_t *button = (elab_button_t *)me;

    assert(me != NULL && me->attr.type == ELAB_DEVICE_BUTTON);
    return button_is_pressed(&button->gesture);
}

void elab_button_set_event_callback(elab_device_t *me, elab_button_cb_t cb)
{
    assert(me != NULL && me->attr.type == ELAB_DEVICE_BUTTON);
    ((elab_button_t *)me)->cb = cb;
}

void elab_button_poll(elab_button_t *me, uint32_t now_ms)
{
    ButtonEventData events[BUTTON_EVENT_CAPACITY];
    bool pressed = me->ops->is_pressed(me);
    size_t count;

    ++me->poll_count;
    if ((me->timing.poll_log_ms != 0U) &&
        ((me->poll_count == 1U) ||
         ((now_ms - me->last_poll_log_ms) >= me->timing.poll_log_ms)))
    {
        me->last_poll_log_ms = now_ms;
        elog_info("%s poll count=%lu raw_pressed=%u debounced=%u armed=%u",
                  me->super.attr.name, (unsigned long)me->poll_count,
                  (unsigned)pressed,
                  (unsigned)button_is_pressed(&me->gesture),
                  (unsigned)me->armed);
    }

    if (pressed != me->sampled_pressed)
    {
        me->sampled_pressed = pressed;
        me->sample_changed_ms = now_ms;
    }

    if (!me->armed)
    {
        /* Require a stable release before accepting the first press. */
        if (!pressed && (now_ms - me->sample_changed_ms) >= me->timing.debounce_ms)
        {
            me->armed = true;
        }
        return;
    }

    if (pressed != button_is_pressed(&me->gesture))
    {
        if ((now_ms - me->sample_changed_ms) >= me->timing.debounce_ms)
        {
            if (!pressed)
            {
                /* Count a hold up to the first sample of the stable release. */
                count = button_process_time(&me->gesture, me->sample_changed_ms,
                                            events, BUTTON_EVENT_CAPACITY);
                publish_events(me, events, count);
            }
            count = button_input_changed(&me->gesture, pressed,
                                         me->sample_changed_ms, false,
                                         events, BUTTON_EVENT_CAPACITY);
            publish_events(me, events, count);
        }
        /* Let a pending release settle before reporting a long hold. */
        return;
    }

    count = button_process_time(&me->gesture, now_ms,
                                events, BUTTON_EVENT_CAPACITY);
    publish_events(me, events, count);
}
