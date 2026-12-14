#ifndef EKIT_PORT_BUTTON_H
#define EKIT_PORT_BUTTON_H

#include "button.h"

typedef struct
{
    void *pin;
    bool active_low;
} port_button_context_t;

/* Bind a registered pin as a pulled input. The context must outlive the button. */
bool port_button_bind(button_t *button, port_button_context_t *context,
                      const char *pin_name, bool active_low,
                      const button_config_t *config);

#endif
