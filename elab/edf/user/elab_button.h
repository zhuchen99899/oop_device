#ifndef ELAB_BUTTON_H
#define ELAB_BUTTON_H

#include "../elab_device.h"
#include "../../3rd/MultiButton/multi_button.h"

enum elab_button_event
{
    ELAB_BUTTON_EVT_PRESSED = 0,
    ELAB_BUTTON_EVT_RELEASE,
    ELAB_BUTTON_EVT_CLICK,
    ELAB_BUTTON_EVT_DOUBLE_CLICK,
    ELAB_BUTTON_EVT_LONGPRESS,
    ELAB_BUTTON_EVT_LONG_RELEASE,
    ELAB_BUTTON_EVT_MAX,
    ELAB_BUTTON_EVT_NONE = ELAB_BUTTON_EVT_MAX,
};

typedef struct elab_button elab_button_t;
typedef void (*elab_button_cb_t)(elab_button_t *me, uint8_t event_id);

typedef struct elab_button_ops
{
    bool (*is_pressed)(elab_button_t *me);
} elab_button_ops_t;

typedef struct
{
    uint16_t debounce_ms;
    uint16_t long_press_ms;
    uint16_t double_click_ms;
    uint16_t poll_log_ms;
} elab_button_timing_t;

struct elab_button
{
    elab_device_t super;
    const elab_button_ops_t *ops;
    elab_button_cb_t cb;
    Button gesture;
    elab_button_timing_t timing;
    bool armed;
    bool sampled_pressed;
    uint32_t sample_changed_ms;
    uint32_t poll_count;
    uint32_t last_poll_log_ms;
};

void elab_button_register(elab_button_t *me, const char *name,
                          const elab_button_ops_t *ops, void *user_data,
                          const elab_button_timing_t *timing);
void elab_button_unregister(elab_button_t *me);
bool elab_button_is_pressed(elab_device_t *me);
void elab_button_wait_for_release(elab_button_t *me);
void elab_button_arm(elab_button_t *me, uint32_t now_ms);
bool elab_button_has_stable_release(const elab_button_t *me, uint32_t now_ms);
void elab_button_set_event_callback(elab_device_t *me, elab_button_cb_t cb);
/* Call from the same task that owns this button. */
void elab_button_poll(elab_button_t *me, uint32_t now_ms);

#endif
