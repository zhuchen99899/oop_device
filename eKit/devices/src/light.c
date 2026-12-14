#include "light.h"

static void apply_brightness(void *context, bool state)
{
    light_t *self = context;
    uint8_t output;
    light_assert_valid(self);
    EKIT_ASSERT(self->brightness > 0 && self->brightness <= 100);
    output = state ? self->brightness : 0;
    self->ops->light_set(self->context, output);
    self->output = output;
}

/* Shared by all lights, independent from the platform's brightness ops. */
static const led_ops_t light_led_ops = {
    .led_set = apply_brightness,
};

bool light_init(light_t *self, const light_ops_t *ops, void *context)
{
    if (self == NULL || ops == NULL || ops->light_set == NULL)
        return false;

    self->ops = ops;
    self->context = context;
    self->brightness = 100;
    self->output = 0;
    return led_init(&self->led, &light_led_ops, self);
}
