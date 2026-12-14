#ifndef EKIT_LIGHT_H
#define EKIT_LIGHT_H

#include "led.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct light light_t;

typedef struct
{
    /* Logical brightness percentage, 0 (off) through 100 (full).
     * Platform owns PWM resolution, polarity and optional gamma mapping.
     */
    void (*light_set)(void *context, uint8_t brightness);
} light_ops_t;

/* Treat fields as private. Do not copy/move an initialized object: the
 * embedded LED context points back to this object. Serialize all accesses.
 */
struct light
{
    led_t led;
    const light_ops_t *ops;
    void *context;
    uint8_t brightness; /* Remembered nonzero ON brightness. */
    uint8_t output;     /* Last commanded hardware brightness. */
};

/* Drives output to zero, remembers 100% for the next ON command.
 * Invalid arguments return false without changing self or touching HW.
 * ops/context must outlive the object; context may be NULL.
 */
bool light_init(light_t *self, const light_ops_t *ops, void *context);

static inline void light_assert_valid(const light_t *self)
{
    EKIT_ASSERT(self != NULL && self->ops != NULL && self->ops->light_set != NULL);
    (void)self;
}

/* Manual output, stops automatic patterns. Out-of-range values return false
 * without changes. Zero turns off but preserves the last nonzero brightness.
 */
static inline bool light_set(light_t *self, uint8_t brightness)
{
    light_assert_valid(self);
    if (brightness > 100)
        return false;
    if (brightness != 0)
        self->brightness = brightness;
    led_set(&self->led, brightness != 0);
    return true;
}

static inline void light_on(light_t *self)
{
    light_assert_valid(self);
    led_on(&self->led);
}

static inline void light_off(light_t *self)
{
    light_assert_valid(self);
    led_off(&self->led);
}

static inline void light_toggle(light_t *self)
{
    light_assert_valid(self);
    led_toggle(&self->led);
}

/* Patterns use the remembered ON brightness, zero for their OFF phases.
 * Same timing and restart/cancellation rules as LED.
 */
static inline bool light_blink(light_t *self, uint32_t on_ms, uint32_t off_ms)
{
    light_assert_valid(self);
    return led_blink(&self->led, on_ms, off_ms);
}

static inline void light_set_value(light_t *self, uint8_t value)
{
    light_assert_valid(self);
    led_set_value(&self->led, value);
}

static inline void light_update(light_t *self, uint32_t elapsed_ms)
{
    light_assert_valid(self);
    led_update(&self->led, elapsed_ms);
}

/* Last commanded output, not hardware feedback. Returns zero in OFF phases. */
static inline uint8_t light_get_brightness(const light_t *self)
{
    light_assert_valid(self);
    return self->output;
}

static inline bool light_is_on(const light_t *self)
{
    return light_get_brightness(self) != 0;
}

#ifdef __cplusplus
}
#endif

#endif /* EKIT_LIGHT_H */
