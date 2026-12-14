#include "button.h"
#include <stdio.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

static bool read_button(void *context)
{
    return *(bool *)context;
}

static void edge(button_t *button, bool *raw, bool pressed)
{
    *raw = pressed;
    button_update(button, 0);
    button_update(button, button->config.debounce_ms);
}

int main(void)
{
    static const button_ops_t ops = {read_button};
    button_config_t config = {20, 100, 300, 0};
    button_t button;
    button_t other;
    bool raw = false;
    bool other_raw = false;

    CHECK(button_init(&button, &ops, &raw, &config));
    edge(&button, &raw, true);
    edge(&button, &raw, false);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_PRESS | BUTTON_EVENT_RELEASE));
    button_update(&button, 299);
    CHECK(button_take_events(&button) == 0);
    button_update(&button, 1);
    CHECK(button_take_event(&button, BUTTON_EVENT_CLICK));
    CHECK(!button_take_event(&button, BUTTON_EVENT_CLICK));

    edge(&button, &raw, true);
    edge(&button, &raw, false);
    (void)button_take_events(&button);
    button_update(&button, 100);
    edge(&button, &raw, true);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_PRESS | BUTTON_EVENT_REPEAT));
    edge(&button, &raw, false);
    CHECK(button_take_event(&button, BUTTON_EVENT_DOUBLE_CLICK));
    CHECK(button_take_events(&button) == BUTTON_EVENT_RELEASE);
    button_update(&button, 1000);
    CHECK(button_take_events(&button) == 0);

    /* A third short click begins a new sequence. */
    edge(&button, &raw, true);
    edge(&button, &raw, false);
    (void)button_take_events(&button);
    button_update(&button, 300);
    CHECK(button_take_events(&button) == BUTTON_EVENT_CLICK);

    /* Exact deadline: single click expires before second press acceptance. */
    edge(&button, &raw, true);
    edge(&button, &raw, false);
    (void)button_take_events(&button);
    button_update(&button, 280);
    edge(&button, &raw, true);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_CLICK | BUTTON_EVENT_PRESS));
    edge(&button, &raw, false);
    CHECK(button_take_events(&button) == BUTTON_EVENT_RELEASE);
    button_update(&button, 300);
    CHECK(button_take_events(&button) == BUTTON_EVENT_CLICK);

    /* One ms inside the deadline: accepted second press suspends timeout. */
    edge(&button, &raw, true);
    edge(&button, &raw, false);
    (void)button_take_events(&button);
    button_update(&button, 279);
    edge(&button, &raw, true);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_PRESS | BUTTON_EVENT_REPEAT));
    button_update(&button, 60);
    CHECK(button_take_events(&button) == 0);
    edge(&button, &raw, false);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_DOUBLE_CLICK | BUTTON_EVENT_RELEASE));

    /* Short + long produces the first click and a distinct long press. */
    edge(&button, &raw, true);
    edge(&button, &raw, false);
    (void)button_take_events(&button);
    edge(&button, &raw, true);
    (void)button_take_events(&button);
    button_update(&button, 100);
    CHECK(button_take_events(&button) == (BUTTON_EVENT_CLICK | BUTTON_EVENT_LONG_PRESS_START));
    edge(&button, &raw, false);
    CHECK(button_take_events(&button) == BUTTON_EVENT_RELEASE);
    button_update(&button, 300);
    CHECK(button_take_events(&button) == 0);

    /* A bounced second edge must not consume the pending click. */
    edge(&button, &raw, true);
    edge(&button, &raw, false);
    (void)button_take_events(&button);
    raw = true;
    button_update(&button, 10);
    button_update(&button, 19);
    raw = false;
    button_update(&button, 1);
    button_update(&button, 270);
    CHECK(button_take_events(&button) == BUTTON_EVENT_CLICK);

    /* Independent pending clicks and large elapsed times. */
    CHECK(button_init(&other, &ops, &other_raw, &config));
    edge(&button, &raw, true);
    edge(&button, &raw, false);
    edge(&other, &other_raw, true);
    edge(&other, &other_raw, false);
    (void)button_take_events(&button);
    (void)button_take_events(&other);
    button_update(&button, UINT32_MAX);
    CHECK(button_take_events(&button) == BUTTON_EVENT_CLICK);
    CHECK(button_take_events(&other) == 0);
    button_update(&other, 300);
    CHECK(button_take_events(&other) == BUTTON_EVENT_CLICK);

    config.double_click_ms = UINT32_MAX;
    CHECK(button_init(&button, &ops, &raw, &config));
    edge(&button, &raw, true);
    edge(&button, &raw, false);
    (void)button_take_events(&button);
    button_update(&button, UINT32_MAX - 1);
    CHECK(button_take_events(&button) == 0);
    button_update(&button, 100);
    CHECK(button_take_events(&button) == BUTTON_EVENT_CLICK);
    return 0;
}
