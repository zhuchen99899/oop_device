#ifndef BSP_CMSIS_QUEUE_STORAGE_H
#define BSP_CMSIS_QUEUE_STORAGE_H

#if defined(CONFIG_CMSIS_RTOS_V2)
#include <zephyr/portability/cmsis_os2.h>
#include <zephyr/portability/cmsis_types.h>
typedef struct cmsis_rtos_msgq_cb cmsis_queue_control_t;
#else
#include "elab/os/cmsis_os.h"
#include "FreeRTOS.h"
typedef StaticQueue_t cmsis_queue_control_t;
#endif

#endif
