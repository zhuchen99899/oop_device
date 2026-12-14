/*
 * eLab PWM controller interface.
 */

#include "elab_pwm.h"

static bool pwm_controller_is_valid(
    const elab_pwm_controller_t *controller)
{
    return elab_pwm_controller_is_ready(controller) &&
           (controller->ops != NULL) &&
           (controller->ops->init != NULL) &&
           (controller->ops->set != NULL);
}

static bool pwm_channel_is_valid(const elab_pwm_controller_t *controller,
                                 elab_pwm_channel_t channel)
{
    return (controller != NULL) &&
           (channel < ELAB_PWM_CHANNEL_COUNT_MAX) &&
           ((controller->channel_mask & (1UL << channel)) != 0U);
}

static bool pwm_flags_are_valid(elab_pwm_flags_t flags)
{
    return (flags & (elab_pwm_flags_t)(~ELAB_PWM_FLAGS_MASK)) == 0U;
}

elab_err_t elab_pwm_controller_register(
    elab_pwm_controller_t *controller,
    const char *name,
    const elab_pwm_controller_ops_t *ops,
    const void *config,
    uint32_t channel_mask)
{
    elab_device_attr_t attr;
    elab_err_t ret;

    if ((controller == NULL) || (name == NULL) || (ops == NULL) ||
        (ops->init == NULL) || (ops->set == NULL) || (channel_mask == 0U))
    {
        return ELAB_ERR_INVALID;
    }

    controller->ops = ops;
    controller->config = config;
    controller->channel_mask = channel_mask;
    controller->ready = false;
    controller->super.ops = NULL;
    controller->super.user_data = (void *)config;

    attr.name = name;
    attr.sole = true;
    attr.type = ELAB_DEVICE_PWM;
    elab_device_register(&controller->super, &attr);

    ret = controller->ops->init(controller);
    controller->ready = (ret == ELAB_OK);
    return ret;
}

elab_pwm_controller_t *elab_pwm_controller_find(const char *name)
{
    elab_device_t *device;

    if (name == NULL)
    {
        return NULL;
    }

    device = elab_device_find(name);
    if ((device == NULL) || (device->attr.type != ELAB_DEVICE_PWM))
    {
        return NULL;
    }

    return (elab_pwm_controller_t *)device;
}

bool elab_pwm_controller_is_ready(
    const elab_pwm_controller_t *controller)
{
    return (controller != NULL) &&
           (controller->super.attr.type == ELAB_DEVICE_PWM) &&
           controller->ready;
}

elab_err_t elab_pwm_set(elab_pwm_controller_t *controller,
                        elab_pwm_channel_t channel,
                        uint32_t period_ns,
                        uint32_t pulse_ns,
                        elab_pwm_flags_t flags)
{
    elab_err_t ret;

    if (!pwm_controller_is_valid(controller) ||
        !pwm_channel_is_valid(controller, channel) ||
        (period_ns == 0U) || (pulse_ns > period_ns) ||
        !pwm_flags_are_valid(flags))
    {
        return ELAB_ERR_INVALID;
    }

    elab_device_lock(&controller->super);
    if (controller->super.power_state != ELAB_DEVICE_ACTIVE)
    {
        ret = ELAB_ERR_BUSY;
    }
    else
    {
        ret = controller->ops->set(controller, channel, period_ns,
                                   pulse_ns, flags);
    }
    elab_device_unlock(&controller->super);
    return ret;
}

elab_err_t elab_pwm_set_spec(const elab_pwm_spec_t *spec,
                             uint32_t pulse_ns)
{
    if ((spec == NULL) || (spec->controller == NULL))
    {
        return ELAB_ERR_INVALID;
    }

    return elab_pwm_set(spec->controller,
                        spec->channel,
                        spec->period_ns,
                        pulse_ns,
                        spec->flags);
}

elab_err_t elab_pwm_set_duty_spec(const elab_pwm_spec_t *spec,
                                  uint8_t duty_percent)
{
    uint32_t pulse_ns;

    if ((spec == NULL) || (duty_percent > 100U))
    {
        return ELAB_ERR_INVALID;
    }

    pulse_ns = (uint32_t)(((uint64_t)spec->period_ns * duty_percent) /
                          100U);
    return elab_pwm_set_spec(spec, pulse_ns);
}
