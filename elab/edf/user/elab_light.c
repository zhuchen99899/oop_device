/*
 * eLab dimmable monochrome light device.
 */

#include "elab_light.h"

static bool light_device_is_valid(const elab_device_t *device)
{
    return (device != NULL) &&
           (device->attr.type == ELAB_DEVICE_LIGHT);
}

static bool light_state_is_valid(const elab_light_state_t *state)
{
    return (state != NULL) &&
           (state->brightness <= ELAB_LIGHT_BRIGHTNESS_MAX);
}

static elab_err_t light_apply(elab_light_t *light,
                              const elab_light_state_t *state)
{
    if ((light == NULL) || (light->backend_ops == NULL) ||
        (light->backend_ops->apply == NULL))
    {
        return ELAB_ERR_INVALID;
    }

    return light->backend_ops->apply(light->backend, state);
}

static elab_err_t light_commit_locked(elab_light_t *light,
                                      const elab_light_state_t *state)
{
    elab_err_t ret;

    if (light->super.power_state != ELAB_DEVICE_ACTIVE)
    {
        return ELAB_ERR_BUSY;
    }
    ret = light_apply(light, state);
    if (ret == ELAB_OK)
    {
        light->state = *state;
    }
    return ret;
}

static elab_err_t light_suspend(elab_device_t *device)
{
    elab_light_t *light = ELAB_LIGHT_CAST(device);
    elab_light_state_t off = light->state;

    /* 关闭本路输出，保留需要恢复的逻辑状态。 */
    off.enabled = false;
    return light_apply(light, &off);
}

static elab_err_t light_resume(elab_device_t *device)
{
    elab_light_t *light = ELAB_LIGHT_CAST(device);

    return light_apply(light, &light->state);
}

elab_err_t elab_light_register_with_backend(
    elab_light_t *light,
    const char *name,
    const elab_light_backend_ops_t *backend_ops,
    void *backend,
    const elab_light_state_t *initial_state)
{
    static const elab_dev_ops_t device_ops =
    {
        .suspend = light_suspend,
        .resume = light_resume,
    };
    const elab_light_state_t default_state = {false, 0U};
    const elab_light_state_t *state = initial_state;
    elab_device_attr_t attr;
    elab_err_t ret;

    if ((light == NULL) || (name == NULL) || (backend_ops == NULL) ||
        (backend_ops->apply == NULL))
    {
        return ELAB_ERR_INVALID;
    }
    if (state == NULL)
    {
        state = &default_state;
    }
    if (!light_state_is_valid(state))
    {
        return ELAB_ERR_INVALID;
    }
    if (elab_device_find(name) != NULL)
    {
        return ELAB_ERR_BUSY;
    }

    light->backend_ops = backend_ops;
    light->backend = backend;
    light->state = *state;
    light->super.ops = &device_ops;
    light->super.user_data = backend;

    /* Establish a known physical state before exposing the device. */
    ret = light_apply(light, state);
    if (ret != ELAB_OK)
    {
        return ret;
    }

    attr.name = name;
    attr.sole = false;
    attr.type = ELAB_DEVICE_LIGHT;
    elab_device_register(&light->super, &attr);
    return ELAB_OK;
}

elab_err_t elab_light_set_state(elab_device_t *device,
                                const elab_light_state_t *state)
{
    elab_light_t *light;
    elab_err_t ret;

    if (!light_device_is_valid(device) || !light_state_is_valid(state))
    {
        return ELAB_ERR_INVALID;
    }

    light = ELAB_LIGHT_CAST(device);
    elab_device_lock(device);
    ret = light_commit_locked(light, state);
    elab_device_unlock(device);
    return ret;
}

elab_err_t elab_light_get_state(elab_device_t *device,
                                elab_light_state_t *state)
{
    elab_light_t *light;

    if (!light_device_is_valid(device) || (state == NULL))
    {
        return ELAB_ERR_INVALID;
    }

    light = ELAB_LIGHT_CAST(device);
    elab_device_lock(device);
    *state = light->state;
    elab_device_unlock(device);
    return ELAB_OK;
}

elab_err_t elab_light_set_enabled(elab_device_t *device, bool enabled)
{
    elab_light_t *light;
    elab_light_state_t state;
    elab_err_t ret;

    if (!light_device_is_valid(device))
    {
        return ELAB_ERR_INVALID;
    }

    light = ELAB_LIGHT_CAST(device);
    elab_device_lock(device);
    state = light->state;
    state.enabled = enabled;
    ret = light_commit_locked(light, &state);
    elab_device_unlock(device);
    return ret;
}

elab_err_t elab_light_set_brightness(elab_device_t *device,
                                     uint8_t brightness)
{
    elab_light_t *light;
    elab_light_state_t state;
    elab_err_t ret;

    if (!light_device_is_valid(device) ||
        (brightness > ELAB_LIGHT_BRIGHTNESS_MAX))
    {
        return ELAB_ERR_INVALID;
    }

    light = ELAB_LIGHT_CAST(device);
    elab_device_lock(device);
    state = light->state;
    state.brightness = brightness;
    ret = light_commit_locked(light, &state);
    elab_device_unlock(device);
    return ret;
}
