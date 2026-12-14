#ifndef EKIT_BUTTON_H
#define EKIT_BUTTON_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "ekit_assert.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct button button_t;

typedef struct
{
    /* Return logical pressed state; platform handles active-low wiring. */
    bool (*button_read)(void *context);
} button_ops_t;

typedef struct
{
    uint32_t debounce_ms;   /* Both edges; zero disables debounce. */
    uint32_t long_press_ms; /* Must be nonzero; measured from debounced press. */
    uint32_t double_click_ms; /* Release-to-next-press window; zero disables. */
    uint32_t long_press_hold_ms; /* HOLD interval after START; zero disables. */
} button_config_t;

typedef enum
{
    BUTTON_EVENT_PRESS = 1u << 0,
    BUTTON_EVENT_RELEASE = 1u << 1,
    BUTTON_EVENT_CLICK = 1u << 2,
    BUTTON_EVENT_LONG_PRESS_START = 1u << 3,
    BUTTON_EVENT_DOUBLE_CLICK = 1u << 4,
    BUTTON_EVENT_REPEAT = 1u << 5,
    BUTTON_EVENT_LONG_PRESS_HOLD = 1u << 6
} button_event_t;

typedef void (*button_callback_t)(button_t *button, button_event_t event, void *context);

enum { BUTTON_EVENT_COUNT = 7 };

/* Treat fields as private after initialization. Serialize all accesses to
 * the same object, including event consumption. No internal locking/heap.
 */
struct button
{
    const button_ops_t *ops;
    void *context;
    button_config_t config;
    uint32_t events;
    uint32_t candidate_ms;
    uint32_t held_ms;
    uint32_t click_elapsed_ms;
    uint32_t hold_elapsed_ms;
    uint32_t repeat_elapsed_ms;
    uint32_t repeat_count;
    bool candidate;
    bool pressed;
    bool long_reported;
    bool click_pending;
    bool second_press;
    bool repeat_pending;
    struct
    {
        button_callback_t callback;
        void *context;
    } handlers[BUTTON_EVENT_COUNT];
};

/* NULL config selects 20 ms debounce, 1000 ms long press, 300 ms double click.
 * The default HOLD interval is 100 ms.
 * Config is copied; ops and context must outlive use of the object.
 * Invalid arguments return false without changing the object or reading HW.
 * Samples once; starts logically released, with no events. A held-at-boot
 * button generates PRESS after debounce, then may generate LONG_PRESS_START.
 */
bool button_init(button_t *self, const button_ops_t *ops, void *context,
                 const button_config_t *config);

/* Register or replace the handler for one event on an initialized button.
 * Pass NULL as callback to detach it. Reinitializing clears all handlers.
 * Callbacks run synchronously after the state update and leave event bits
 * available to the polling API. Keep callbacks short and do not call
 * button_update() or button_init() on the same button from a callback.
 * Any callback context must stay valid while registered.
 */
bool button_attach(button_t *self, button_event_t event,
                   button_callback_t callback, void *context);

/* Poll regularly (e.g. every 5 ms); elapsed_ms is time since previous sample,
 * or since init for the first update. Read once, do not reconstruct missed
 * edges. A newly observed raw transition starts debounce at zero, since its
 * actual time within the sampling interval is unknown.
 */
void button_update(button_t *self, uint32_t elapsed_ms);

static inline void button_assert_valid(const button_t *self)
{
    EKIT_ASSERT(self != NULL && self->ops != NULL
                && self->ops->button_read != NULL);
    (void)self;
}

static inline bool button_is_pressed(const button_t *self)
{
    button_assert_valid(self);
    return self->pressed;
}

/* Number of presses in the latest sequence, including the first (1).
 * Saturates at UINT32_MAX; retained until a new sequence or reinitialization.
 * REPEAT accompanies PRESS on each subsequent press within double_click_ms,
 * including third/further presses after DOUBLE_CLICK. Zero window disables it.
 */
static inline uint32_t button_get_repeat_count(const button_t *self)
{
    button_assert_valid(self);
    return self->repeat_count;
}

/* Consume one event kind. Repeated events of the same kind coalesce; there
 * is no event ordering/count queue. LONG_PRESS_START fires once per hold and
 * suppresses CLICK for that hold. PRESS/RELEASE are still generated.
 * With double-click enabled, CLICK waits for the window to expire; two short
 * presses produce DOUBLE_CLICK on the second release, without CLICK.
 */
static inline bool button_take_event(button_t *self, button_event_t event)
{
    uint32_t mask = (uint32_t)event;
    bool pending;
    button_assert_valid(self);
    EKIT_ASSERT(event == BUTTON_EVENT_PRESS || event == BUTTON_EVENT_RELEASE
                || event == BUTTON_EVENT_CLICK || event == BUTTON_EVENT_LONG_PRESS_START
                || event == BUTTON_EVENT_DOUBLE_CLICK || event == BUTTON_EVENT_REPEAT
                || event == BUTTON_EVENT_LONG_PRESS_HOLD);
    pending = (self->events & mask) != 0;
    self->events &= ~mask;
    return pending;
}

/* Consume all pending event bits in one operation (not atomic). */
static inline uint32_t button_take_events(button_t *self)
{
    uint32_t events;
    button_assert_valid(self);
    events = self->events;
    self->events = 0;
    return events;
}

#ifdef __cplusplus
}
#endif

#endif /* EKIT_BUTTON_H */
