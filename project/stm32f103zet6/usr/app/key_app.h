#ifndef APP_KEY_APP_H
#define APP_KEY_APP_H

#include <stdbool.h>

/* Start the polling timer once after the RTOS and board buttons are ready. */
bool key_app_start(void);

#endif
