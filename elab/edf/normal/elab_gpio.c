/*
 * eLab GPIO controller interface.
 */

#include "elab_gpio.h"

static bool gpio_controller_is_valid(
    const elab_gpio_controller_t *controller)
{
    const elab_gpio_controller_ops_t *ops;

    if (!elab_gpio_controller_is_ready(controller))
    {
        return false;
    }

    ops = controller->ops;
    return (ops != NULL) &&
           (ops->init != NULL) &&
           (ops->pin_configure != NULL) &&
           (ops->get_status_raw != NULL) &&
           (ops->set_status_raw != NULL);
}

static bool gpio_pin_is_valid(elab_gpio_pin_t pin)
{
    return pin < ELAB_GPIO_PIN_COUNT_MAX;
}

static uint32_t gpio_pin_mask(elab_gpio_pin_t pin)
{
    return 1UL << pin;
}

static bool gpio_pin_is_active_low(
    const elab_gpio_controller_t *controller,
    elab_gpio_pin_t pin)
{
    return (controller->active_low_mask & gpio_pin_mask(pin)) != 0U;
}

static bool gpio_status_to_raw(const elab_gpio_controller_t *controller,
                               elab_gpio_pin_t pin,
                               bool logical_status)
{
    return gpio_pin_is_active_low(controller, pin) ?
           !logical_status : logical_status;
}

static bool gpio_status_to_logical(const elab_gpio_controller_t *controller,
                                   elab_gpio_pin_t pin,
                                   bool raw_status)
{
    return gpio_pin_is_active_low(controller, pin) ?
           !raw_status : raw_status;
}

/*
 * Convert a logical initial output state to the physical state consumed by
 * the low-level driver. The active-low flag itself is retained so the generic
 * layer can remember the pin's logical polarity after configuration.
 */
static elab_gpio_flags_t gpio_config_flags_to_raw(elab_gpio_flags_t flags)
{
    bool init_low;
    bool init_high;

    if (((flags & ELAB_GPIO_OUTPUT_INIT_LOGICAL) == 0U) ||
        ((flags & ELAB_GPIO_ACTIVE_LOW) == 0U))
    {
        return flags;
    }

    init_low = (flags & ELAB_GPIO_OUTPUT_INIT_LOW) != 0U;
    init_high = (flags & ELAB_GPIO_OUTPUT_INIT_HIGH) != 0U;
    flags &= ~(ELAB_GPIO_OUTPUT_INIT_LOW |
               ELAB_GPIO_OUTPUT_INIT_HIGH |
               ELAB_GPIO_OUTPUT_INIT_LOGICAL);

    if (init_low)
    {
        flags |= ELAB_GPIO_OUTPUT_INIT_HIGH;
    }
    if (init_high)
    {
        flags |= ELAB_GPIO_OUTPUT_INIT_LOW;
    }

    return flags;
}

elab_err_t elab_gpio_controller_register(
    elab_gpio_controller_t *controller,
    const char *name,
    const elab_gpio_controller_ops_t *ops,
    const void *config)
{
    elab_device_attr_t attr;
    elab_err_t ret;

    if ((controller == NULL) || (name == NULL) || (ops == NULL) ||
        (ops->init == NULL) || (ops->pin_configure == NULL) ||
        (ops->get_status_raw == NULL) || (ops->set_status_raw == NULL))
    {
        return ELAB_ERR_INVALID;
    }

    controller->ops = ops;
    controller->config = config;
    controller->active_low_mask = 0U;
    controller->ready = false;
    controller->super.ops = NULL;
    controller->super.user_data = (void *)config;

    attr.name = name;
    attr.sole = true;
    attr.type = ELAB_DEVICE_GPIO;
    elab_device_register(&controller->super, &attr);

    ret = controller->ops->init(controller);
    controller->ready = (ret == ELAB_OK);
    return ret;
}

elab_gpio_controller_t *elab_gpio_controller_find(const char *name)
{
    elab_device_t *device;

    if (name == NULL)
    {
        return NULL;
    }

    device = elab_device_find(name);
    if ((device == NULL) || (device->attr.type != ELAB_DEVICE_GPIO))
    {
        return NULL;
    }

    return (elab_gpio_controller_t *)device;
}

bool elab_gpio_controller_is_ready(const elab_gpio_controller_t *controller)
{
    return (controller != NULL) &&
           (controller->super.attr.type == ELAB_DEVICE_GPIO) &&
           controller->ready;
}

elab_err_t elab_gpio_pin_configure(elab_gpio_controller_t *controller,
                                   elab_gpio_pin_t pin,
                                   elab_gpio_flags_t flags)
{
    uint32_t pin_mask;
    elab_err_t ret;

    if (!gpio_controller_is_valid(controller) || !gpio_pin_is_valid(pin))
    {
        return ELAB_ERR_INVALID;
    }

    ret = controller->ops->pin_configure(
        controller,
        pin,
        gpio_config_flags_to_raw(flags));
    if (ret != ELAB_OK)
    {
        return ret;
    }

    pin_mask = gpio_pin_mask(pin);
    if ((flags & ELAB_GPIO_ACTIVE_LOW) != 0U)
    {
        controller->active_low_mask |= pin_mask;
    }
    else
    {
        controller->active_low_mask &= ~pin_mask;
    }

    return ELAB_OK;
}

elab_err_t elab_gpio_pin_configure_spec(const elab_gpio_spec_t *spec,
                                        elab_gpio_flags_t extra_flags)
{
    if ((spec == NULL) || (spec->controller == NULL))
    {
        return ELAB_ERR_INVALID;
    }

    return elab_gpio_pin_configure(spec->controller,
                                   spec->pin,
                                   spec->flags | extra_flags);
}

elab_err_t elab_gpio_pin_get(elab_gpio_controller_t *controller,
                             elab_gpio_pin_t pin,
                             bool *status)
{
    bool raw_status;
    elab_err_t ret;

    if (status == NULL)
    {
        return ELAB_ERR_INVALID;
    }

    ret = elab_gpio_pin_get_raw(controller, pin, &raw_status);
    if (ret == ELAB_OK)
    {
        *status = gpio_status_to_logical(controller, pin, raw_status);
    }

    return ret;
}

elab_err_t elab_gpio_pin_set(elab_gpio_controller_t *controller,
                             elab_gpio_pin_t pin,
                             bool status)
{
    if (!gpio_controller_is_valid(controller) || !gpio_pin_is_valid(pin))
    {
        return ELAB_ERR_INVALID;
    }

    return controller->ops->set_status_raw(
        controller,
        pin,
        gpio_status_to_raw(controller, pin, status));
}

elab_err_t elab_gpio_pin_get_spec(const elab_gpio_spec_t *spec, bool *status)
{
    if (spec == NULL)
    {
        return ELAB_ERR_INVALID;
    }

    return elab_gpio_pin_get(spec->controller, spec->pin, status);
}

elab_err_t elab_gpio_pin_set_spec(const elab_gpio_spec_t *spec, bool status)
{
    if (spec == NULL)
    {
        return ELAB_ERR_INVALID;
    }

    return elab_gpio_pin_set(spec->controller, spec->pin, status);
}

elab_err_t elab_gpio_pin_get_raw(elab_gpio_controller_t *controller,
                                 elab_gpio_pin_t pin,
                                 bool *status)
{
    if (!gpio_controller_is_valid(controller) ||
        !gpio_pin_is_valid(pin) ||
        (status == NULL))
    {
        return ELAB_ERR_INVALID;
    }

    return controller->ops->get_status_raw(controller, pin, status);
}

elab_err_t elab_gpio_pin_set_raw(elab_gpio_controller_t *controller,
                                 elab_gpio_pin_t pin,
                                 bool status)
{
    if (!gpio_controller_is_valid(controller) || !gpio_pin_is_valid(pin))
    {
        return ELAB_ERR_INVALID;
    }

    return controller->ops->set_status_raw(controller, pin, status);
}

elab_err_t elab_gpio_pin_get_raw_spec(const elab_gpio_spec_t *spec,
                                      bool *status)
{
    if (spec == NULL)
    {
        return ELAB_ERR_INVALID;
    }

    return elab_gpio_pin_get_raw(spec->controller, spec->pin, status);
}

elab_err_t elab_gpio_pin_set_raw_spec(const elab_gpio_spec_t *spec,
                                      bool status)
{
    if (spec == NULL)
    {
        return ELAB_ERR_INVALID;
    }

    return elab_gpio_pin_set_raw(spec->controller, spec->pin, status);
}

elab_err_t elab_gpio_pin_interrupt_configure(
    elab_gpio_controller_t *controller,
    elab_gpio_pin_t pin,
    elab_gpio_int_flags_t flags)
{
    if (!gpio_controller_is_valid(controller) ||
        !gpio_pin_is_valid(pin) ||
        ((flags & ~ELAB_GPIO_INT_EDGE_BOTH) != 0U) ||
        (controller->ops->pin_interrupt_configure == NULL))
    {
        return ELAB_ERR_INVALID;
    }

    return controller->ops->pin_interrupt_configure(
        controller, pin, flags);
}

elab_err_t elab_gpio_pin_interrupt_configure_spec(
    const elab_gpio_spec_t *spec,
    elab_gpio_int_flags_t flags)
{
    elab_gpio_int_flags_t physical_flags = flags;
    elab_gpio_int_flags_t logical_flags =
        flags & (ELAB_GPIO_INT_EDGE_TO_ACTIVE |
                 ELAB_GPIO_INT_EDGE_TO_INACTIVE);

    if ((spec == NULL) || (spec->controller == NULL))
    {
        return ELAB_ERR_INVALID;
    }
    if (logical_flags != 0U)
    {
        if (((flags & ELAB_GPIO_INT_EDGE_BOTH) != 0U) ||
            (logical_flags == (ELAB_GPIO_INT_EDGE_TO_ACTIVE |
                               ELAB_GPIO_INT_EDGE_TO_INACTIVE)))
        {
            return ELAB_ERR_INVALID;
        }
        if (logical_flags == ELAB_GPIO_INT_EDGE_TO_ACTIVE)
        {
            physical_flags =
                ((spec->flags & ELAB_GPIO_ACTIVE_LOW) != 0U) ?
                ELAB_GPIO_INT_EDGE_FALLING : ELAB_GPIO_INT_EDGE_RISING;
        }
        else
        {
            physical_flags =
                ((spec->flags & ELAB_GPIO_ACTIVE_LOW) != 0U) ?
                ELAB_GPIO_INT_EDGE_RISING : ELAB_GPIO_INT_EDGE_FALLING;
        }
    }

    return elab_gpio_pin_interrupt_configure(
        spec->controller, spec->pin, physical_flags);
}

void elab_gpio_init_callback(elab_gpio_callback_t *callback,
                             elab_gpio_callback_handler_t handler,
                             uint32_t pin_mask,
                             void *user_data)
{
    if (callback == NULL)
    {
        return;
    }
    callback->next = NULL;
    callback->controller = NULL;
    callback->handler = handler;
    callback->user_data = user_data;
    callback->pin_mask = pin_mask;
}

elab_err_t elab_gpio_add_callback(elab_gpio_controller_t *controller,
                                  elab_gpio_callback_t *callback)
{
    if (!gpio_controller_is_valid(controller) ||
        (callback == NULL) || (callback->handler == NULL) ||
        (callback->pin_mask == 0U) ||
        (controller->ops->manage_callback == NULL))
    {
        return ELAB_ERR_INVALID;
    }
    return controller->ops->manage_callback(controller, callback, true);
}

elab_err_t elab_gpio_remove_callback(elab_gpio_controller_t *controller,
                                     elab_gpio_callback_t *callback)
{
    if (!gpio_controller_is_valid(controller) ||
        (callback == NULL) ||
        (controller->ops->manage_callback == NULL))
    {
        return ELAB_ERR_INVALID;
    }
    return controller->ops->manage_callback(controller, callback, false);
}

elab_err_t elab_gpio_add_callback_spec(const elab_gpio_spec_t *spec,
                                       elab_gpio_callback_t *callback)
{
    if ((spec == NULL) || (callback == NULL) ||
        !gpio_pin_is_valid(spec->pin) ||
        ((callback->pin_mask & gpio_pin_mask(spec->pin)) == 0U))
    {
        return ELAB_ERR_INVALID;
    }
    return elab_gpio_add_callback(spec->controller, callback);
}

elab_err_t elab_gpio_remove_callback_spec(const elab_gpio_spec_t *spec,
                                          elab_gpio_callback_t *callback)
{
    if ((spec == NULL) || (callback == NULL))
    {
        return ELAB_ERR_INVALID;
    }
    return elab_gpio_remove_callback(spec->controller, callback);
}
