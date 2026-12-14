/*
 * eLab monochrome light device.
 */

#ifndef ELAB_LIGHT_H
#define ELAB_LIGHT_H

#include "../elab_device_def.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ELAB_LIGHT_BRIGHTNESS_MAX        (100U)

typedef struct elab_light_state
{
    bool enabled;
    /* Brightness as a percentage, from 0 to 100. */
    uint8_t brightness;
} elab_light_state_t;

typedef struct elab_light_backend_ops
{
    /* Apply one complete logical state atomically. */
    elab_err_t (*apply)(void *backend,
                        const elab_light_state_t *state);
} elab_light_backend_ops_t;

typedef struct elab_light
{
    elab_device_t super;
    const elab_light_backend_ops_t *backend_ops;
    void *backend;
    elab_light_state_t state;
} elab_light_t;

#define ELAB_LIGHT_CAST(_device)         ((elab_light_t *)(_device))

elab_err_t elab_light_register_with_backend(
    elab_light_t *light,
    const char *name,
    const elab_light_backend_ops_t *backend_ops,
    void *backend,
    const elab_light_state_t *initial_state);

elab_err_t elab_light_set_state(elab_device_t *device,
                                const elab_light_state_t *state);

elab_err_t elab_light_get_state(elab_device_t *device,
                                elab_light_state_t *state);

elab_err_t elab_light_set_enabled(elab_device_t *device, bool enabled);

elab_err_t elab_light_set_brightness(elab_device_t *device,
                                     uint8_t brightness);

#ifdef __cplusplus
}
#endif

#endif /* ELAB_LIGHT_H */
