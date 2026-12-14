#ifndef EKIT_PORT_LED_ELAB_H
#define EKIT_PORT_LED_ELAB_H

#include "led.h"
#include "elab/edf/normal/elab_pin.h"

typedef struct
{
    elab_device_t *pin;
    bool active_low;
} port_led_elab_context_t;

/* Called after EDF pin registration. context must outlive the LED object. */
bool port_led_elab_bind(led_t *led, port_led_elab_context_t *context,
                        const char *pin_name, bool active_low);

#endif
