#ifndef BOARD_LED_H
#define BOARD_LED_H

#include "led.h"

/* "led0" / "led1". Application task owns access after startup. */
led_t *board_led_find(const char *name);

#endif
