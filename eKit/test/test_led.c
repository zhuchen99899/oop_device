#include "led.h"
#include <assert.h>
#include <stddef.h>

typedef struct
{
    bool lit;
    unsigned int calls;
} fake_led_t;

static void fake_set(void *context, bool state)
{
    fake_led_t *hardware = context;
    hardware->lit = state;
    ++hardware->calls;
}

static void no_context_set(void *context, bool state)
{
    assert(context == NULL);
    (void)state;
}

int main(void)
{
    static const led_ops_t ops = {fake_set};
    static const led_ops_t invalid_ops = {NULL};
    static const led_ops_t no_context_ops = {no_context_set};
    led_t led;
    led_t other;
    fake_led_t first = {true, 0};
    fake_led_t second = {false, 0};

    assert(!led_init(NULL, &ops, &first));
    assert(!led_init(&led, NULL, &first));
    assert(!led_init(&led, &invalid_ops, &first));
    assert(first.calls == 0);
    assert(led_init(&led, &ops, &first));
    assert(!first.lit && !led_is_on(&led) && first.calls == 1);
    led_on(&led);
    assert(first.lit && led_is_on(&led) && first.calls == 2);
    led_toggle(&led);
    assert(!first.lit && !led_is_on(&led));
    led_toggle(&led);
    assert(first.lit && led_is_on(&led));
    assert(led_init(&other, &ops, &second));
    assert(led.ops == other.ops);
    led_set(&other, true);
    led_off(&led);
    assert(!first.lit && second.lit && led_is_on(&other));
    assert(!led_init(&other, &invalid_ops, &first));
    led_off(&other);
    assert(!second.lit && !led_is_on(&other));

    assert(led_blink(&led, 100, 300));
    led_update(&led, 99);
    assert(first.lit);
    led_update(&led, 1);
    assert(!first.lit);
    assert(!led_blink(&led, 0, 300));
    led_update(&led, 300);
    assert(first.lit);
    /* Missed cycles are skipped with at most one hardware write. */
    {
        unsigned int calls = first.calls;
        led_update(&led, 4000100);
        assert(!first.lit && first.calls == calls + 1);
    }
    led_off(&led);
    led_update(&led, UINT32_MAX);
    assert(!first.lit);
    assert(led_blink(&led, UINT32_MAX, UINT32_MAX));
    led_update(&led, UINT32_MAX);
    assert(!first.lit);
    led_update(&led, UINT32_MAX);
    assert(first.lit);

    led_set_value(&led, 2);
    led_update(&led, 2000);
    assert(!first.lit);
    led_update(&led, 500);
    assert(first.lit); /* First short flash. */
    led_update(&led, 500);
    assert(!first.lit);
    led_update(&led, 500);
    assert(first.lit); /* Second short flash. */
    led_update(&led, 500);
    assert(!first.lit);
    led_update(&led, 1999);
    assert(!first.lit);
    led_update(&led, 1);
    assert(first.lit); /* Next long flash. */
    led_set_value(&led, 0);
    led_update(&led, 2000);
    assert(!first.lit);
    led_update(&led, 2000);
    assert(first.lit);
    led_set_value(&led, 255);
    led_update(&led, 257000);
    assert(!first.lit); /* Last short flash just ended. */
    led_update(&led, 2000);
    assert(first.lit);
    led_set_value(&other, 1);
    led_update(&led, 2000);
    assert(!first.lit && second.lit); /* Independent schedules. */
    led_toggle(&other);
    led_update(&other, 5000);
    assert(!second.lit); /* Manual command cancels pattern. */

    assert(led_init(&other, &no_context_ops, NULL));
    led_on(&other);
    assert(led_is_on(&other));
    return 0;
}
