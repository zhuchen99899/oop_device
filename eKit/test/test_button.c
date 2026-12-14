#include "button.h"
#include <stdio.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

typedef struct
{
    bool pressed;
    unsigned int reads;
} fake_button_t;

static bool read_button(void *context)
{
    fake_button_t *hardware = context;
    ++hardware->reads;
    return hardware->pressed;
}

static bool read_without_context(void *context)
{
    (void)context;
    return false;
}

typedef struct
{
    button_t *button;
    button_event_t event;
    unsigned int calls;
} callback_log_t;

static void record_callback(button_t *button, button_event_t event, void *context)
{
    callback_log_t *log = context;
    log->button = button;
    log->event = event;
    ++log->calls;
}

static int test_callbacks(void)
{
    static const button_ops_t ops = {read_button};
    const button_config_t config = {0, 100, 0, 10};
    fake_button_t hardware = {false, 0};
    button_t button;
    callback_log_t press = {0};
    callback_log_t hold = {0};

    CHECK(button_init(&button, &ops, &hardware, &config));
    CHECK(!button_attach(&button, (button_event_t)(BUTTON_EVENT_PRESS |
                                                  BUTTON_EVENT_RELEASE),
                         record_callback, &press));
    CHECK(button_attach(&button, BUTTON_EVENT_PRESS, record_callback, &press));
    CHECK(button_attach(&button, BUTTON_EVENT_LONG_PRESS_HOLD, record_callback, &hold));
    button_update(&button, 100);
    CHECK(press.calls == 0 && hold.calls == 0);

    hardware.pressed = true;
    button_update(&button, 0);
    CHECK(press.calls == 1 && press.button == &button && press.event == BUTTON_EVENT_PRESS);
    button_update(&button, 110);
    button_update(&button, 10);
    CHECK(press.calls == 1 && hold.calls == 2);
    CHECK(hold.button == &button && hold.event == BUTTON_EVENT_LONG_PRESS_HOLD);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_PRESS |
                                         BUTTON_EVENT_LONG_PRESS_START |
                                         BUTTON_EVENT_LONG_PRESS_HOLD));

    CHECK(button_attach(&button, BUTTON_EVENT_PRESS, NULL, NULL));
    hardware.pressed = false;
    button_update(&button, 0);
    hardware.pressed = true;
    button_update(&button, 0);
    CHECK(press.calls == 1 && button_take_event(&button, BUTTON_EVENT_PRESS));

    CHECK(button_init(&button, &ops, &hardware, &config));
    button_update(&button, 0);
    button_update(&button, 110);
    CHECK(hold.calls == 2 && button_take_event(&button, BUTTON_EVENT_LONG_PRESS_HOLD));
    return 0;
}

int main(void)
{
    static const button_ops_t ops = {read_button};
    static const button_ops_t invalid_ops = {NULL};
    static const button_ops_t null_context_ops = {read_without_context};
    button_config_t config = {20, 100, 0, 0};
    button_config_t invalid_config = {20, 0, 0, 0};
    fake_button_t first = {false, 0};
    fake_button_t second = {true, 0};
    button_t button;
    button_t other;

    CHECK(!button_init(NULL, &ops, &first, NULL));
    CHECK(!button_init(&button, NULL, &first, NULL));
    CHECK(!button_init(&button, &invalid_ops, &first, NULL));
    CHECK(!button_init(&button, &ops, &first, &invalid_config));
    CHECK(first.reads == 0);
    CHECK(button_init(&button, &ops, &first, &config));
    CHECK(first.reads == 1 && !button_is_pressed(&button));
    CHECK(button_take_events(&button) == 0);

    /* First observation of a changed input receives no historical credit. */
    first.pressed = true;
    button_update(&button, UINT32_MAX);
    CHECK(!button_is_pressed(&button));
    button_update(&button, 19);
    CHECK(!button_is_pressed(&button));
    first.pressed = false; /* Press bounce resets debounce. */
    button_update(&button, 1);
    first.pressed = true;
    button_update(&button, 1);
    button_update(&button, 20);
    CHECK(button_is_pressed(&button));
    CHECK(button_take_event(&button, BUTTON_EVENT_PRESS));
    CHECK(!button_take_event(&button, BUTTON_EVENT_PRESS));

    button_update(&button, 10);
    first.pressed = false;
    button_update(&button, 5);
    button_update(&button, 19);
    CHECK(button_is_pressed(&button));
    first.pressed = true; /* Release bounce must not emit release/click. */
    button_update(&button, 1);
    CHECK(button_take_events(&button) == 0);
    first.pressed = false;
    button_update(&button, 1);
    button_update(&button, 20);
    CHECK(!button_is_pressed(&button));
    CHECK(button_take_events(&button) == (BUTTON_EVENT_RELEASE | BUTTON_EVENT_CLICK));
    CHECK(button_take_events(&button) == 0);

    first.pressed = true;
    button_update(&button, 5);
    button_update(&button, 20);
    CHECK(button_take_event(&button, BUTTON_EVENT_PRESS));
    button_update(&button, 99);
    CHECK(!button_take_event(&button, BUTTON_EVENT_LONG_PRESS_START));
    button_update(&button, 1);
    CHECK(button_take_event(&button, BUTTON_EVENT_LONG_PRESS_START));
    button_update(&button, UINT32_MAX);
    CHECK(!button_take_event(&button, BUTTON_EVENT_LONG_PRESS_START));
    first.pressed = false;
    button_update(&button, 5);
    button_update(&button, 20);
    CHECK(button_take_events(&button) == BUTTON_EVENT_RELEASE);

    /* Held-at-boot debounce; config is copied, ops is shared. */
    CHECK(button_init(&other, &ops, &second, &config));
    config.long_press_ms = 1;
    CHECK(other.config.long_press_ms == 100 && other.ops == button.ops);
    button_update(&other, 20);
    CHECK(button_take_events(&other) == BUTTON_EVENT_PRESS);
    CHECK(!button_is_pressed(&button));
    button_update(&other, 80);
    second.pressed = false;
    button_update(&other, 0);
    button_update(&other, 20); /* Long threshold coincides with release. */
    CHECK(button_take_events(&other) == (BUTTON_EVENT_LONG_PRESS_START | BUTTON_EVENT_RELEASE));
    CHECK(!button_init(&other, &ops, &first, &invalid_config));
    CHECK(other.context == &second && other.config.long_press_ms == 100);

    /* No debounce, saturating counters and event coalescing. */
    config.debounce_ms = 0;
    config.long_press_ms = UINT32_MAX;
    first.pressed = false;
    CHECK(button_init(&button, &ops, &first, &config));
    first.pressed = true;
    button_update(&button, 0);
    button_update(&button, UINT32_MAX - 1);
    CHECK(!button_take_event(&button, BUTTON_EVENT_LONG_PRESS_START));
    button_update(&button, 100);
    CHECK(button_take_event(&button, BUTTON_EVENT_LONG_PRESS_START));
    first.pressed = false;
    button_update(&button, 0);
    first.pressed = true;
    button_update(&button, 0);
    first.pressed = false;
    button_update(&button, 0);
    CHECK(button_take_events(&button) ==
          (BUTTON_EVENT_PRESS | BUTTON_EVENT_RELEASE | BUTTON_EVENT_CLICK));
    CHECK(button_init(&other, &null_context_ops, NULL, NULL));
    CHECK(other.config.debounce_ms == 20 && other.config.long_press_ms == 1000
          && other.config.double_click_ms == 300 && other.config.long_press_hold_ms == 100);
    button_update(&other, 5);
    CHECK(button_take_events(&other) == 0);
    CHECK(test_callbacks() == 0);
    return 0;
}
