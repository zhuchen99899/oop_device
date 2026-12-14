#ifndef EKIT_LED_H
#define EKIT_LED_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "ekit_assert.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct led led_t;
/* One shared, immutable table per platform implementation. */
typedef struct
{
    void (*led_set)(void *context, bool state);
} led_ops_t;

/* Internal mode values, exposed for the inline implementation only. */
enum { LED_STEADY, LED_BLINK, LED_VALUE };

/* Initialize with led_init() before use. Treat fields as read-only afterward.
 * Calls on the same object must be serialized by the caller.
 */
struct led
{
    /* Component state; hardware details belong in context. */
    const led_ops_t *ops;
    void *context;
    bool state;
    uint8_t mode;
    uint8_t value;
    uint32_t on_ms;
    uint32_t off_ms;
    uint64_t phase_ms;
};

/* ops and ops->led_set are required; context may be NULL.
 * The table and context must outlive all uses of this object.
 * On success, drives the LED off. On invalid arguments, returns false
 * without changing the object or calling the hardware.
 * Callbacks are synchronous and must complete the requested action.
 */
bool led_init(led_t *self, const led_ops_t *ops, void *context);

/* Internal precondition check. Requires a successfully initialized object;
 * assertions cannot establish the validity of an arbitrary/dangling pointer.
 */
static inline void led_assert_valid(const led_t *self)
{
    EKIT_ASSERT(self != NULL && self->ops != NULL && self->ops->led_set != NULL);
    (void)self;
}

/* Internal helper: apply an output without changing the active mode.
 * Kept separate so automatic pattern updates do not cancel themselves.
 * -o0时不进行优化 -o2 -os 进行优化代码效率
 */
static inline void led_apply(led_t *self, bool state)
{
    led_assert_valid(self);
    self->ops->led_set(self->context, state);
    self->state = state;
}

static inline void led_set(led_t *self, bool state)
{
    led_assert_valid(self);
    self->mode = LED_STEADY;
    self->phase_ms = 0;
    led_apply(self, state);
}

static inline void led_on(led_t *self)
{
    led_set(self, true);
}

static inline void led_off(led_t *self)
{
    led_set(self, false);
}

static inline void led_toggle(led_t *self)
{
    led_assert_valid(self);
    led_set(self, !self->state);
}
/* Starts immediately ON. Zero durations are rejected without changes.
 * Calling again restarts the pattern. Manual set/on/off/toggle stops it.
 */
bool led_blink(led_t *self, uint32_t on_ms, uint32_t off_ms);
/* Repeats one 2000 ms long flash followed by value 500 ms short flashes.
 * Flashes are separated by 500 ms OFF; each group ends with 2000 ms OFF.
 * value == 0 repeats the long flash only. Calling again restarts the group.
 */
void led_set_value(led_t *self, uint8_t value);
/* Supply elapsed milliseconds since the previous update (not a timestamp).
 * Nonblocking, no clock/RTOS dependency. Late updates skip missed edges and
 * apply only the current state; poll frequently for faithful pulse timing.
 */
void led_update(led_t *self, uint32_t elapsed_ms);
/* Returns the last commanded state, without reading hardware. */
static inline bool led_is_on(const led_t *self)
{
    led_assert_valid(self);
    return self->state;
}

#ifdef __cplusplus
}
#endif

#endif /* EKIT_LED_H */
