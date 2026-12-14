#ifndef BOARD_BUTTON_H
#define BOARD_BUTTON_H

#include "button.h"

/* "key0" / "key1". The key task owns updates and event consumption. */
button_t *board_button_find(const char *name);

#endif
