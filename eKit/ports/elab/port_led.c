#include "port_led.h"

static void set_pin(void *argument, bool state)
{
    const port_led_elab_context_t *context = argument;
    EKIT_ASSERT(context != NULL && context->pin != NULL);
    elab_pin_set_status(context->pin, state != context->active_low);
}

static const led_ops_t pin_led_ops = {
    .led_set = set_pin,
};

bool port_led_elab_bind(led_t *led, port_led_elab_context_t *context,
                        const char *pin_name, bool active_low)
{
    elab_device_t *pin;
    if (led == NULL || context == NULL || pin_name == NULL)
        return false;
    pin = elab_device_find(pin_name);
    if (pin == NULL || pin->attr.type != ELAB_DEVICE_PIN)
        return false;

    context->pin = pin;
    context->active_low = active_low;
    elab_pin_set_mode(pin, PIN_MODE_OUTPUT_PP);
    return led_init(led, &pin_led_ops, context);
}
