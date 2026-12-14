#include "port_button.h"
#include "elab/edf/normal/elab_pin.h"

static bool read_pin(void *argument)
{
    const port_button_context_t *context = argument;
    return elab_pin_get_status(context->pin) != context->active_low;
}

bool port_button_bind(button_t *button, port_button_context_t *context,
                      const char *pin_name, bool active_low,
                      const button_config_t *config)
{
    static const button_ops_t ops = {.button_read = read_pin};
    if (button == NULL || context == NULL || pin_name == NULL)
        return false;

    elab_device_t *pin = elab_device_find(pin_name);
    if (pin == NULL || pin->attr.type != ELAB_DEVICE_PIN)
        return false;

    elab_pin_set_mode(pin, active_low ? PIN_MODE_INPUT_PULLUP : PIN_MODE_INPUT_PULLDOWN);
    context->pin = pin;
    context->active_low = active_low;
    return button_init(button, &ops, context, config);
}
