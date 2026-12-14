/*
 * eLab logical RGB light device.
 */

#include "elab_rgb.h"
#include "../elab_pm.h"
#include <string.h>

static bool rgb_device_is_valid(const elab_device_t *device)
{
    return (device != NULL) &&
           (device->attr.type == ELAB_DEVICE_RGB);
}

static bool rgb_state_is_valid(const elab_rgb_state_t *state)
{
    return (state != NULL) &&
           (state->brightness <= ELAB_RGB_BRIGHTNESS_MAX);
}

static elab_err_t rgb_apply(elab_rgb_t *rgb,
                            const elab_rgb_state_t *state)
{
    if ((rgb == NULL) || (rgb->backend_ops == NULL) ||
        (rgb->backend_ops->apply == NULL))
    {
        return ELAB_ERR_INVALID;
    }

    if (rgb->use_pixels)
    {
        return rgb->backend_ops->apply_pixels(rgb->backend, state, rgb->pixels,
                                              rgb->pixel_count);
    }
    return rgb->backend_ops->apply(rgb->backend, state);
}

static elab_err_t rgb_commit_locked(elab_rgb_t *rgb,
                                    const elab_rgb_state_t *state)
{
    elab_err_t ret;

    if (rgb->super.power_state != ELAB_DEVICE_ACTIVE)
    {
        return ELAB_ERR_BUSY;
    }
    elab_pm_lock();
    ret = rgb_apply(rgb, state);
    elab_pm_unlock();
    if (ret == ELAB_OK)
    {
        rgb->state = *state;
    }
    return ret;
}

static elab_err_t rgb_commit_uniform_locked(elab_rgb_t *rgb,
                                            const elab_rgb_state_t *state)
{
    bool use_pixels = rgb->use_pixels;
    rgb->use_pixels = false;
    elab_err_t ret = rgb_commit_locked(rgb, state);

    if (ret != ELAB_OK)
    {
        rgb->use_pixels = use_pixels;
    }
    return ret;
}

static elab_err_t rgb_suspend(elab_device_t *device)
{
    elab_rgb_t *rgb = ELAB_RGB_CAST(device);
    elab_rgb_state_t off_state = rgb->state;

    off_state.enabled = false;
    return rgb_apply(rgb, &off_state);
}

static elab_err_t rgb_resume(elab_device_t *device)
{
    return rgb_apply(ELAB_RGB_CAST(device),
                     &ELAB_RGB_CAST(device)->state);
}

static const elab_dev_ops_t rgb_device_ops =
{
    .suspend = rgb_suspend,
    .resume = rgb_resume,
};

elab_err_t elab_rgb_register_with_backend(
    elab_rgb_t *rgb,
    const char *name,
    const elab_rgb_backend_ops_t *backend_ops,
    void *backend,
    const elab_rgb_state_t *initial_state)
{
    const elab_rgb_state_t default_state =
    {
        false,
        {0U, 0U, 0U},
        0U,
    };
    const elab_rgb_state_t *state = initial_state;
    elab_device_attr_t attr;
    elab_err_t ret;

    if ((rgb == NULL) || (name == NULL) || (backend_ops == NULL) ||
        (backend_ops->apply == NULL))
    {
        return ELAB_ERR_INVALID;
    }
    if (state == NULL)
    {
        state = &default_state;
    }
    if (!rgb_state_is_valid(state))
    {
        return ELAB_ERR_INVALID;
    }
    if (elab_device_find(name) != NULL)
    {
        return ELAB_ERR_BUSY;
    }

    rgb->backend_ops = backend_ops;
    rgb->backend = backend;
    rgb->state = *state;
    rgb->pixels = NULL;
    rgb->pixel_count = 0U;
    rgb->use_pixels = false;
    rgb->super.ops = &rgb_device_ops;
    rgb->super.user_data = backend;

    /* Establish a known physical state before exposing the device. */
    ret = rgb_apply(rgb, state);
    if (ret != ELAB_OK)
    {
        return ret;
    }

    attr.name = name;
    attr.sole = false;
    attr.type = ELAB_DEVICE_RGB;
    elab_device_register(&rgb->super, &attr);
    return ELAB_OK;
}

elab_err_t elab_rgb_register_strip(elab_rgb_t *rgb, const char *name,
                                    const elab_rgb_backend_ops_t *ops, void *backend,
                                    uint32_t *pixels, uint16_t count,
                                    const elab_rgb_state_t *initial_state)
{
    if (ops == NULL || ops->apply_pixels == NULL || pixels == NULL || count == 0U)
    {
        return ELAB_ERR_INVALID;
    }

    elab_err_t ret = elab_rgb_register_with_backend(rgb, name, ops, backend, initial_state);
    if (ret == ELAB_OK)
    {
        rgb->pixels = pixels;
        rgb->pixel_count = count;
    }
    return ret;
}

elab_err_t elab_rgb_set_state(elab_device_t *device,
                              const elab_rgb_state_t *state)
{
    elab_rgb_t *rgb;
    elab_err_t ret;

    if (!rgb_device_is_valid(device) || !rgb_state_is_valid(state))
    {
        return ELAB_ERR_INVALID;
    }

    rgb = ELAB_RGB_CAST(device);
    elab_device_lock(device);
    ret = rgb_commit_uniform_locked(rgb, state);
    elab_device_unlock(device);
    return ret;
}

elab_err_t elab_rgb_get_state(elab_device_t *device,
                              elab_rgb_state_t *state)
{
    elab_rgb_t *rgb;

    if (!rgb_device_is_valid(device) || (state == NULL))
    {
        return ELAB_ERR_INVALID;
    }

    rgb = ELAB_RGB_CAST(device);
    elab_device_lock(device);
    *state = rgb->state;
    elab_device_unlock(device);
    return ELAB_OK;
}

elab_err_t elab_rgb_set_enabled(elab_device_t *device, bool enabled)
{
    elab_rgb_t *rgb;
    elab_rgb_state_t state;
    elab_err_t ret;

    if (!rgb_device_is_valid(device))
    {
        return ELAB_ERR_INVALID;
    }

    rgb = ELAB_RGB_CAST(device);
    elab_device_lock(device);
    state = rgb->state;
    state.enabled = enabled;
    ret = rgb_commit_locked(rgb, &state);
    elab_device_unlock(device);
    return ret;
}

elab_err_t elab_rgb_set_color(elab_device_t *device,
                              uint8_t red,
                              uint8_t green,
                              uint8_t blue)
{
    elab_rgb_t *rgb;
    elab_rgb_state_t state;
    elab_err_t ret;

    if (!rgb_device_is_valid(device))
    {
        return ELAB_ERR_INVALID;
    }

    rgb = ELAB_RGB_CAST(device);
    elab_device_lock(device);
    state = rgb->state;
    state.color.red = red;
    state.color.green = green;
    state.color.blue = blue;
    ret = rgb_commit_uniform_locked(rgb, &state);
    elab_device_unlock(device);
    return ret;
}

elab_err_t elab_rgb_set_color_hex(elab_device_t *device, uint32_t color)
{
    if (color > 0xFFFFFFU)
    {
        return ELAB_ERR_INVALID;
    }
    return elab_rgb_set_color(device, (uint8_t)(color >> 16U),
                              (uint8_t)(color >> 8U), (uint8_t)color);
}

static elab_err_t set_pixels(elab_device_t *device, const uint32_t *pixels,
                              uint16_t count, bool refresh, uint8_t brightness)
{
    if (!rgb_device_is_valid(device) || pixels == NULL)
    {
        return ELAB_ERR_INVALID;
    }

    elab_rgb_t *rgb = ELAB_RGB_CAST(device);
    if (count == 0U || count != rgb->pixel_count)
    {
        return ELAB_ERR_INVALID;
    }
    for (uint16_t i = 0U; i < count; ++i)
    {
        if (pixels[i] > 0xFFFFFFU)
        {
            return ELAB_ERR_INVALID;
        }
    }

    elab_device_lock(device);
    elab_err_t ret = ELAB_ERR_BUSY;
    if (device->power_state == ELAB_DEVICE_ACTIVE)
    {
        elab_pm_lock();
        elab_rgb_state_t state = rgb->state;
        if (refresh)
        {
            state.enabled = true;
            state.brightness = brightness;
        }
        ret = rgb->backend_ops->apply_pixels(rgb->backend, &state, pixels, count);
        elab_pm_unlock();
        if (ret == ELAB_OK)
        {
            memmove(rgb->pixels, pixels, count * sizeof(*pixels));
            rgb->use_pixels = true;
            rgb->state = state;
        }
    }
    elab_device_unlock(device);
    return ret;
}

elab_err_t elab_rgb_set_pixels(elab_device_t *device, const uint32_t *pixels, uint16_t count)
{
    return set_pixels(device, pixels, count, false, 0U);
}

elab_err_t elab_rgb_refresh_pixels(elab_device_t *device, const uint32_t *pixels,
                                   uint16_t count, uint8_t brightness)
{
    if (brightness > ELAB_RGB_BRIGHTNESS_MAX)
    {
        return ELAB_ERR_INVALID;
    }
    return set_pixels(device, pixels, count, true, brightness);
}

elab_err_t elab_rgb_set_brightness(elab_device_t *device,
                                   uint8_t brightness)
{
    elab_rgb_t *rgb;
    elab_rgb_state_t state;
    elab_err_t ret;

    if (!rgb_device_is_valid(device) ||
        (brightness > ELAB_RGB_BRIGHTNESS_MAX))
    {
        return ELAB_ERR_INVALID;
    }

    rgb = ELAB_RGB_CAST(device);
    elab_device_lock(device);
    state = rgb->state;
    state.brightness = brightness;
    ret = rgb_commit_locked(rgb, &state);
    elab_device_unlock(device);
    return ret;
}

/* Mode and output state shared by the controls for a four-board assembly. */
static const elab_rgb_modes_ops_t *mode_ops;
static elab_rgb_modes_state_t mode_state =
{
    .rgb = 0xFFFFFFU,
    .rgb_brightness = 80U,
    .gradient_time = 10U,
    .flow_speed = 10U,
    .flow_direction = 1U,
    .social_time = 10U,
};
static uint8_t hue_start;
static uint8_t hue_end = 255U;
static uint8_t alarm_base_mask;
static uint32_t last_render_ms;
static uint32_t effect_start_ms;
static bool color_change_pending;
static bool alarm_change_pending;

static elab_err_t apply_white(uint8_t mask, uint8_t brightness)
{
    if (mode_ops == NULL)
    {
        return ELAB_ERR_INVALID;
    }
    elab_err_t result = mode_ops->apply_white(mask, brightness);
    if (result == ELAB_OK)
    {
        mode_state.white_mask = mask;
        mode_state.white_brightness = brightness;
    }
    return result;
}

elab_err_t elab_rgb_modes_init(const elab_rgb_modes_ops_t *ops, uint8_t white_brightness)
{
    if (ops == NULL || ops->apply_white == NULL || ops->rgb_enabled == NULL ||
        ops->apply_rgb == NULL || ops->render_rgb == NULL || ops->now_ms == NULL ||
        ops->pixel_count == 0U)
    {
        return ELAB_ERR_INVALID;
    }
    mode_ops = ops;
    return apply_white(0U, white_brightness);
}

uint8_t elab_rgb_modes_white_mask(void)
{
    return mode_state.white_mask;
}

static uint8_t enabled_rgb_mask(void)
{
    uint8_t mask = 0U;
    for (unsigned i = 0U; i < ELAB_RGB_BOARD_COUNT; ++i)
    {
        if (mode_ops->rgb_enabled(i))
        {
            mask |= (uint8_t)(1U << i);
        }
    }
    return mask;
}

elab_rgb_modes_state_t elab_rgb_modes_get_state(void)
{
    elab_rgb_modes_state_t snapshot = mode_state;
    if (mode_ops != NULL)
    {
        snapshot.rgb_mask = mode_state.red_alarm ? alarm_base_mask : enabled_rgb_mask();
    }
    return snapshot;
}

elab_err_t elab_rgb_modes_set_white_mask(uint8_t mask)
{
    return apply_white(mask, mode_state.white_brightness);
}

static elab_err_t apply_rgb(uint8_t mask, uint32_t color)
{
    if (mode_ops == NULL)
    {
        return ELAB_ERR_INVALID;
    }
    for (unsigned i = 0U; i < ELAB_RGB_BOARD_COUNT; ++i)
    {
        elab_err_t result = mode_ops->apply_rgb(i, (mask & (1U << i)) != 0U, color,
                                               mode_state.rgb_brightness);
        if (result != ELAB_OK)
        {
            return result;
        }
    }
    return ELAB_OK;
}

elab_err_t elab_rgb_modes_apply_static(uint8_t mask, uint32_t color)
{
    if (mask > 0x0FU || color > 0xFFFFFFU)
    {
        return ELAB_ERR_INVALID;
    }

    elab_err_t result = apply_rgb(mask, mask != 0U ? color : mode_state.rgb);
    if (result != ELAB_OK)
    {
        return result;
    }

    if (mask != 0U)
    {
        mode_state.rgb = color;
    }
    mode_state.red_alarm = false;
    mode_state.effect = ELAB_RGB_EFFECT_STATIC;
    color_change_pending = true;
    return ELAB_OK;
}

bool elab_rgb_modes_take_color_change(void)
{
    bool changed = color_change_pending;
    color_change_pending = false;
    return changed;
}

static uint32_t hue_color(uint8_t hue)
{
    uint16_t position = (uint16_t)hue * 6U;
    uint32_t rising = position & 255U;
    uint32_t falling = 255U - rising;
    switch (position >> 8U)
    {
        case 0: return 0xFF0000U | (rising << 8U);
        case 1: return (falling << 16U) | 0x00FF00U;
        case 2: return 0x00FF00U | rising;
        case 3: return (falling << 8U) | 0x0000FFU;
        case 4: return (rising << 16U) | 0x0000FFU;
        default: return 0xFF0000U | falling;
    }
}

static bool sos_on(uint32_t elapsed)
{
    uint32_t t = elapsed % 6500U;
    if (t >= 1500U && t < 4200U)
    {
        t -= 1500U;
        return t < 2200U && t % 800U < 600U;
    }
    if (t >= 4200U)
    {
        t -= 4200U;
    }
    return t < 1000U && t % 400U < 200U;
}

static bool render(bool force)
{
    static const uint32_t flow_colors[] =
    {
        0xFF0000U, 0xFF7F00U, 0xFFFF00U, 0x00FF00U,
        0x0000FFU, 0x4B0082U, 0x9400D3U,
    };
    if (mode_ops == NULL)
    {
        return false;
    }
    size_t pixel_count = mode_ops->pixel_count;
    uint32_t ms = mode_ops->now_ms();
    uint32_t elapsed = ms - effect_start_ms;
    bool animated = mode_state.red_alarm || mode_state.effect != ELAB_RGB_EFFECT_STATIC;
    if (!force && (!animated || ms - last_render_ms < 50U))
    {
        return true;
    }
    last_render_ms = ms;
    bool applied = true;

    for (unsigned i = 0U; i < ELAB_RGB_BOARD_COUNT; ++i)
    {
        bool enabled = mode_ops->rgb_enabled(i);
        if (!enabled && !mode_state.red_alarm)
        {
            continue;
        }
        uint32_t pixels[pixel_count];
        uint8_t brightness = mode_state.rgb_brightness;
        if (mode_state.red_alarm)
        {
            brightness = sos_on(elapsed) ? brightness : 0U;
        }
        else if (mode_state.effect == ELAB_RGB_EFFECT_FLASH)
        {
            uint32_t half_period = (mode_state.social_time ? mode_state.social_time : 1U) * 100U;
            brightness = (elapsed / half_period) % 2U != 0U ? brightness : 0U;
        }
        else if (mode_state.effect == ELAB_RGB_EFFECT_BREATHE || mode_state.effect == ELAB_RGB_EFFECT_GRADIENT)
        {
            uint32_t units = mode_state.effect == ELAB_RGB_EFFECT_GRADIENT ? mode_state.gradient_time : mode_state.social_time;
            uint32_t period = (units ? units : 10U) * 100U;
            uint32_t phase = elapsed % period;
            uint32_t level = phase <= period / 2U ? phase : period - phase;
            brightness = (uint8_t)(brightness * level * 2U / period);
        }

        for (unsigned j = 0U; j < pixel_count; ++j)
        {
            pixels[j] = mode_state.red_alarm ? 0xFF0000U : mode_state.rgb;
            if (!mode_state.red_alarm && mode_state.effect == ELAB_RGB_EFFECT_RAINBOW)
            {
                uint32_t duration = (mode_state.gradient_time ? mode_state.gradient_time : 1U) * 100U;
                uint8_t distance = (uint8_t)(hue_end - hue_start);
                pixels[j] = hue_color((uint8_t)(hue_start + (elapsed % duration) * distance / duration));
            }
            else if (!mode_state.red_alarm && mode_state.effect == ELAB_RGB_EFFECT_FLOW)
            {
                uint32_t step = elapsed / ((mode_state.flow_speed ? mode_state.flow_speed : 10U) * 10U);
                unsigned shift = step % pixel_count;
                unsigned position = mode_state.flow_direction == 2U ? j + pixel_count - shift : j + shift;
                pixels[j] = flow_colors[position % (sizeof(flow_colors) / sizeof(flow_colors[0]))];
            }
        }
        if (mode_ops->render_rgb(i, pixels, brightness) != ELAB_OK)
        {
            applied = false;
        }
    }
    return applied;
}

bool elab_rgb_modes_set_outputs(uint8_t white_mask, uint8_t rgb_mask)
{
    if (apply_white(white_mask, mode_state.white_brightness) != ELAB_OK ||
        apply_rgb(rgb_mask, mode_state.rgb) != ELAB_OK)
    {
        return false;
    }
    if (mode_state.red_alarm)
    {
        alarm_base_mask = rgb_mask;
    }
    return render(true);
}

bool elab_rgb_modes_set_brightness(uint8_t rgb_brightness, uint8_t white_brightness)
{
    if (apply_white(mode_state.white_mask, white_brightness) != ELAB_OK)
    {
        return false;
    }
    mode_state.rgb_brightness = rgb_brightness;
    return render(true);
}

bool elab_rgb_modes_set_color(uint32_t rgb)
{
    mode_state.rgb = rgb;
    return render(true);
}

static bool set_effect(elab_rgb_effect_t effect)
{
    if (mode_ops == NULL)
    {
        return false;
    }
    mode_state.effect = effect;
    effect_start_ms = mode_ops->now_ms();
    return render(true);
}

bool elab_rgb_modes_set_gradient(bool enabled, uint8_t duration)
{
    mode_state.gradient_time = duration;
    hue_start = 0U;
    hue_end = 255U;
    return set_effect(enabled ? ELAB_RGB_EFFECT_GRADIENT : ELAB_RGB_EFFECT_STATIC);
}

bool elab_rgb_modes_set_rainbow(uint8_t start, uint8_t end)
{
    hue_start = start;
    hue_end = end;
    return set_effect(ELAB_RGB_EFFECT_RAINBOW);
}

bool elab_rgb_modes_set_flow(bool enabled, uint8_t speed, uint8_t direction)
{
    mode_state.flow_speed = speed;
    mode_state.flow_direction = direction;
    return set_effect(enabled ? ELAB_RGB_EFFECT_FLOW : ELAB_RGB_EFFECT_STATIC);
}

bool elab_rgb_modes_set_social(elab_rgb_effect_t effect, uint8_t period)
{
    mode_state.social_time = period;
    return set_effect(effect);
}

bool elab_rgb_modes_set_alarm(bool enabled)
{
    if (mode_ops == NULL)
    {
        return false;
    }
    if (enabled && !mode_state.red_alarm)
    {
        alarm_base_mask = enabled_rgb_mask();
    }
    else if (!enabled && mode_state.red_alarm && apply_rgb(alarm_base_mask, mode_state.rgb) != ELAB_OK)
    {
        return false;
    }
    mode_state.red_alarm = enabled;
    effect_start_ms = mode_ops->now_ms();
    return render(true);
}

bool elab_rgb_modes_toggle_alarm(void)
{
    bool previous = mode_state.red_alarm;
    bool applied = elab_rgb_modes_set_alarm(!previous);
    alarm_change_pending |= previous != mode_state.red_alarm;
    return applied;
}

bool elab_rgb_modes_take_alarm_change(void)
{
    bool changed = alarm_change_pending;
    alarm_change_pending = false;
    return changed;
}

void elab_rgb_modes_poll(void)
{
    (void)render(false);
}
