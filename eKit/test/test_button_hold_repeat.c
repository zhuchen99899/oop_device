#include "button.h"
#include <stdio.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

static bool read_button(void *context)
{
    return *(bool *)context;
}

int main(void)
{
    static const button_ops_t ops = {read_button};
    button_config_t config = {0, 100, 300, 40};
    button_t button;
    button_t other;
    bool raw = false;
    bool other_raw = false;

    CHECK(button_init(&button, &ops, &raw, &config));
    raw = true;
    button_update(&button, 0);
    CHECK(button_take_events(&button) == BUTTON_EVENT_PRESS);
    CHECK(button_get_repeat_count(&button) == 1);
    button_update(&button, 100);
    CHECK(button_take_events(&button) == BUTTON_EVENT_LONG_PRESS_START);
    button_update(&button, 39);
    CHECK(button_take_events(&button) == 0);
    button_update(&button, 1);
    CHECK(button_take_event(&button, BUTTON_EVENT_LONG_PRESS_HOLD));
    CHECK(!button_take_event(&button, BUTTON_EVENT_LONG_PRESS_HOLD));
    button_update(&button, 0);
    CHECK(button_take_events(&button) == 0);
    button_update(&button, 1000); /* Missed intervals coalesce, phase preserved. */
    CHECK(button_take_events(&button) == BUTTON_EVENT_LONG_PRESS_HOLD);
    button_update(&button, 39);
    CHECK(button_take_events(&button) == 0);
    button_update(&button, 1);
    CHECK(button_take_events(&button) == BUTTON_EVENT_LONG_PRESS_HOLD);
    raw = false;
    button_update(&button, 0);
    CHECK(button_take_events(&button) == BUTTON_EVENT_RELEASE);
    button_update(&button, 1000);
    CHECK(button_take_events(&button) == 0);

    raw = true;
    button_update(&button, 0);
    CHECK(button_get_repeat_count(&button) == 1);
    (void)button_take_events(&button);
    button_update(&button, 10);
    raw = false;
    button_update(&button, 0);
    CHECK(button_take_events(&button) == BUTTON_EVENT_RELEASE);
    button_update(&button, 279);
    raw = true;
    button_update(&button, 0);
    CHECK(button_get_repeat_count(&button) == 2);
    CHECK(button_take_event(&button, BUTTON_EVENT_REPEAT));
    CHECK(button_take_events(&button) == BUTTON_EVENT_PRESS);
    button_update(&button, 10);
    raw = false;
    button_update(&button, 0);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_RELEASE | BUTTON_EVENT_DOUBLE_CLICK));
    button_update(&button, 10);
    raw = true;
    button_update(&button, 0);
    CHECK(button_get_repeat_count(&button) == 3);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_PRESS | BUTTON_EVENT_REPEAT));
    raw = false;
    button_update(&button, 10);
    (void)button_take_events(&button);
    button_update(&button, 300); /* Sequence deadline: next press starts at 1. */
    CHECK(button_take_events(&button) == BUTTON_EVENT_CLICK);
    raw = true;
    button_update(&button, 0);
    CHECK(button_get_repeat_count(&button) == 1);
    CHECK(button_take_events(&button) == BUTTON_EVENT_PRESS);

    /* Large late sample can report START and one overdue HOLD together. */
    CHECK(button_init(&other, &ops, &other_raw, &config));
    other_raw = true;
    button_update(&other, 0);
    (void)button_take_events(&other);
    button_update(&other, 195);
    CHECK(button_take_events(&other) ==
          (BUTTON_EVENT_LONG_PRESS_START | BUTTON_EVENT_LONG_PRESS_HOLD));
    button_update(&other, 24);
    CHECK(button_take_events(&other) == 0);
    button_update(&other, 1);
    CHECK(button_take_events(&other) == BUTTON_EVENT_LONG_PRESS_HOLD);
    CHECK(button_take_events(&button) == 0); /* Independent instances. */

    /* Overflow at the long threshold still preserves elapsed HOLD time. */
    config.long_press_ms = UINT32_MAX;
    config.long_press_hold_ms = 1;
    raw = true;
    CHECK(button_init(&button, &ops, &raw, &config));
    button_update(&button, 0);
    (void)button_take_events(&button);
    button_update(&button, UINT32_MAX - 1);
    CHECK(button_take_events(&button) == 0);
    button_update(&button, 2);
    CHECK(button_take_events(&button) ==
          (BUTTON_EVENT_LONG_PRESS_START | BUTTON_EVENT_LONG_PRESS_HOLD));

    config.long_press_ms = 100;
    config.long_press_hold_ms = UINT32_MAX;
    CHECK(button_init(&button, &ops, &raw, &config));
    button_update(&button, 0);
    (void)button_take_events(&button);
    button_update(&button, 100);
    CHECK(button_take_events(&button) == BUTTON_EVENT_LONG_PRESS_START);
    button_update(&button, UINT32_MAX - 1);
    CHECK(button_take_events(&button) == 0);
    button_update(&button, 2);
    CHECK(button_take_events(&button) == BUTTON_EVENT_LONG_PRESS_HOLD);

    /* Setting the window and HOLD interval to zero disables both features. */
    config.double_click_ms = 0;
    config.long_press_hold_ms = 0;
    raw = false;
    CHECK(button_init(&button, &ops, &raw, &config));
    raw = true;
    button_update(&button, 0);
    (void)button_take_events(&button);
    raw = false;
    button_update(&button, 10);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_RELEASE | BUTTON_EVENT_CLICK));
    raw = true;
    button_update(&button, 0);
    CHECK(button_get_repeat_count(&button) == 1);
    CHECK(button_take_events(&button) == BUTTON_EVENT_PRESS);
    button_update(&button, UINT32_MAX);
    CHECK(button_take_events(&button) == BUTTON_EVENT_LONG_PRESS_START);
    button_update(&button, UINT32_MAX);
    CHECK(button_take_events(&button) == 0);
    return 0;
}
