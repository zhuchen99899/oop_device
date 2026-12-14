/*
 * eLab logical RGB light device.
 */

#ifndef ELAB_RGB_H
#define ELAB_RGB_H

#include "../elab_device_def.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ELAB_RGB_BRIGHTNESS_MAX          (100U)
#define ELAB_RGB_COMPONENT_MAX           (255U)

typedef struct elab_rgb_color
{
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} elab_rgb_color_t;

typedef struct elab_rgb_state
{
    bool enabled;
    elab_rgb_color_t color;
    uint8_t brightness;
} elab_rgb_state_t;

typedef struct elab_rgb_backend_ops
{
    /* Apply one complete logical state atomically. */
    elab_err_t (*apply)(void *backend,
                        const elab_rgb_state_t *state);
    elab_err_t (*apply_pixels)(void *backend, const elab_rgb_state_t *state,
                               const uint32_t *pixels, uint16_t count);
} elab_rgb_backend_ops_t;

typedef struct elab_rgb
{
    elab_device_t super;
    const elab_rgb_backend_ops_t *backend_ops;
    void *backend;
    elab_rgb_state_t state;
    uint32_t *pixels;
    uint16_t pixel_count;
    bool use_pixels;
} elab_rgb_t;

#define ELAB_RGB_CAST(_device)           ((elab_rgb_t *)(_device))

elab_err_t elab_rgb_register_with_backend(
    elab_rgb_t *rgb,
    const char *name,
    const elab_rgb_backend_ops_t *backend_ops,
    void *backend,
    const elab_rgb_state_t *initial_state);

elab_err_t elab_rgb_register_strip(elab_rgb_t *rgb, const char *name,
                                    const elab_rgb_backend_ops_t *ops, void *backend,
                                    uint32_t *pixels, uint16_t count,
                                    const elab_rgb_state_t *initial_state);

/* Set a uniform 0xRRGGBB color, preserving enable and brightness. */
elab_err_t elab_rgb_set_color_hex(elab_device_t *device, uint32_t color);

/* Refresh a strip from a complete array of 0xRRGGBB colors. */
elab_err_t elab_rgb_set_pixels(elab_device_t *device, const uint32_t *pixels,
                               uint16_t count);

elab_err_t elab_rgb_refresh_pixels(elab_device_t *device, const uint32_t *pixels,
                                   uint16_t count, uint8_t brightness);

elab_err_t elab_rgb_set_state(elab_device_t *device,
                              const elab_rgb_state_t *state);

elab_err_t elab_rgb_get_state(elab_device_t *device,
                              elab_rgb_state_t *state);

elab_err_t elab_rgb_set_enabled(elab_device_t *device, bool enabled);

elab_err_t elab_rgb_set_color(elab_device_t *device,
                              uint8_t red,
                              uint8_t green,
                              uint8_t blue);

elab_err_t elab_rgb_set_brightness(elab_device_t *device,
                                   uint8_t brightness);

#define ELAB_RGB_BOARD_COUNT 4U

typedef enum
{
    ELAB_RGB_EFFECT_STATIC,
    ELAB_RGB_EFFECT_GRADIENT,
    ELAB_RGB_EFFECT_RAINBOW,
    ELAB_RGB_EFFECT_FLOW,
    ELAB_RGB_EFFECT_BREATHE,
    ELAB_RGB_EFFECT_FLASH,
} elab_rgb_effect_t;

typedef struct
{
    uint32_t rgb;
    uint8_t rgb_brightness;
    uint8_t white_brightness;
    uint8_t white_mask;
    uint8_t rgb_mask;
    elab_rgb_effect_t effect;
    uint8_t gradient_time;
    uint8_t flow_speed;
    uint8_t flow_direction;
    uint8_t social_time;
    bool red_alarm;
} elab_rgb_modes_state_t;

typedef struct
{
    elab_err_t (*apply_white)(uint8_t mask, uint8_t brightness);
    bool (*rgb_enabled)(unsigned index);
    elab_err_t (*apply_rgb)(unsigned index, bool enabled, uint32_t color, uint8_t brightness);
    elab_err_t (*render_rgb)(unsigned index, const uint32_t *pixels, uint8_t brightness);
    uint32_t (*now_ms)(void);
    size_t pixel_count;
} elab_rgb_modes_ops_t;

/* Callers serialize updates and snapshot reads for the shared light assembly. */
elab_err_t elab_rgb_modes_init(const elab_rgb_modes_ops_t *ops, uint8_t white_brightness);
elab_rgb_modes_state_t elab_rgb_modes_get_state(void);
uint8_t elab_rgb_modes_white_mask(void);
elab_err_t elab_rgb_modes_set_white_mask(uint8_t mask);
/* A zero RGB mask disables all strips while retaining the cached color. */
elab_err_t elab_rgb_modes_apply_static(uint8_t mask, uint32_t color);
bool elab_rgb_modes_take_color_change(void);
bool elab_rgb_modes_set_outputs(uint8_t white_mask, uint8_t rgb_mask);
bool elab_rgb_modes_set_brightness(uint8_t rgb_brightness, uint8_t white_brightness);
bool elab_rgb_modes_set_color(uint32_t rgb);
bool elab_rgb_modes_set_gradient(bool enabled, uint8_t duration);
bool elab_rgb_modes_set_rainbow(uint8_t start, uint8_t end);
bool elab_rgb_modes_set_flow(bool enabled, uint8_t speed, uint8_t direction);
bool elab_rgb_modes_set_social(elab_rgb_effect_t effect, uint8_t period);
bool elab_rgb_modes_set_alarm(bool enabled);
bool elab_rgb_modes_toggle_alarm(void);
bool elab_rgb_modes_take_alarm_change(void);
void elab_rgb_modes_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* ELAB_RGB_H */
