#include "light.h"
#include <stdio.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

typedef struct
{
    uint8_t brightness;
    unsigned int calls;
} fake_light_t;

static void set_brightness(void *context, uint8_t brightness)
{
    fake_light_t *hardware = context;
    hardware->brightness = brightness;
    ++hardware->calls;
}

static void set_without_context(void *context, uint8_t brightness)
{
    (void)context;
    (void)brightness;
}

int main(void)
{
    static const light_ops_t ops = {set_brightness};
    static const light_ops_t invalid_ops = {NULL};
    static const light_ops_t null_context_ops = {set_without_context};
    light_t light;
    light_t other;
    fake_light_t first = {50, 0};
    fake_light_t second = {50, 0};

    CHECK(!light_init(NULL, &ops, &first));
    CHECK(!light_init(&light, NULL, &first));
    CHECK(!light_init(&light, &invalid_ops, &first));
    CHECK(first.calls == 0);
    CHECK(light_init(&light, &ops, &first));
    CHECK(first.calls == 1 && first.brightness == 0 && !light_is_on(&light));
    light_on(&light);
    CHECK(first.brightness == 100 && light_get_brightness(&light) == 100);
    CHECK(light_set(&light, 35));
    CHECK(first.brightness == 35);
    light_off(&light);
    CHECK(first.brightness == 0 && light_get_brightness(&light) == 0);
    light_on(&light);
    CHECK(first.brightness == 35);
    CHECK(light_set(&light, 0));
    light_toggle(&light);
    CHECK(first.brightness == 35);
    light_toggle(&light);
    CHECK(first.brightness == 0);
    CHECK(!light_set(&light, 101));
    CHECK(!light_set(&light, 255));
    CHECK(first.brightness == 0);

    CHECK(light_init(&other, &ops, &second));
    CHECK(light_set(&other, 80));
    CHECK(light_blink(&light, 100, 300));
    CHECK(first.brightness == 35 && second.brightness == 80);
    light_update(&light, 99);
    CHECK(first.brightness == 35);
    light_update(&light, 1);
    CHECK(first.brightness == 0 && !light_is_on(&light));
    CHECK(!light_blink(&light, 0, 300));
    CHECK(!light_set(&light, 101));
    light_update(&light, 300);
    CHECK(first.brightness == 35); /* Invalid calls did not cancel pattern. */
    {
        unsigned int calls = first.calls;
        light_update(&light, 4000100);
        CHECK(first.brightness == 0 && first.calls == calls + 1);
    }
    CHECK(light_set(&light, 60)); /* Manual set cancels the pattern. */
    light_update(&light, 100);
    CHECK(first.brightness == 60);

    light_set_value(&light, 2);
    light_update(&light, 2000);
    CHECK(first.brightness == 0);
    light_update(&light, 500);
    CHECK(first.brightness == 60);
    light_update(&light, 500);
    CHECK(first.brightness == 0);
    light_update(&light, 500);
    CHECK(first.brightness == 60);
    light_update(&light, 500);
    CHECK(first.brightness == 0);
    light_update(&light, 2000);
    CHECK(first.brightness == 60);
    light_set_value(&light, 0);
    light_update(&light, 2000);
    CHECK(first.brightness == 0);
    light_update(&light, 2000);
    CHECK(first.brightness == 60);
    light_set_value(&light, 255);
    light_update(&light, 257000);
    CHECK(first.brightness == 0);
    light_update(&light, 2000);
    CHECK(first.brightness == 60);
    light_off(&light);
    light_update(&light, UINT32_MAX);
    CHECK(first.brightness == 0 && second.brightness == 80);
    CHECK(light_blink(&light, UINT32_MAX, UINT32_MAX));
    light_update(&light, UINT32_MAX);
    CHECK(first.brightness == 0);
    light_update(&light, UINT32_MAX);
    CHECK(first.brightness == 60);
    CHECK(!light_init(&light, &invalid_ops, &second));
    light_off(&light);
    CHECK(first.brightness == 0 && second.brightness == 80);
    CHECK(light_set(&light, 1));
    CHECK(first.brightness == 1);
    CHECK(light_init(&other, &null_context_ops, NULL));
    light_on(&other);
    CHECK(light_get_brightness(&other) == 100);
    return 0;
}
