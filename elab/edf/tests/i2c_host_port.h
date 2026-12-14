/* Host-only RTOS/common seam. Tests compile the real EDF sources unchanged. */
#ifndef I2C_HOST_PORT_H
#define I2C_HOST_PORT_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#define ELAB_DEF_H
#define ELAB_COMMON_H
#define CMSIS_OS2_H_
typedef enum { ELAB_OK=0, ELAB_ERROR=-1, ELAB_ERR_EMPTY=-2, ELAB_ERR_FULL=-3,
    ELAB_ERR_TIMEOUT=-4, ELAB_ERR_BUSY=-5, ELAB_ERR_NO_MEMORY=-6,
    ELAB_ERR_IO=-7, ELAB_ERR_INVALID=-8, ELAB_ERR_BUS=-13 } elab_err_t;
typedef void *osMutexId_t;
typedef void *osThreadId_t;
typedef enum { osOK=0, osError=-1, osErrorTimeout=-2 } osStatus_t;
typedef struct { const char *name; uint32_t attr_bits; void *cb_mem; uint32_t cb_size; } osMutexAttr_t;
typedef struct { const char *name; uint32_t attr_bits; int32_t priority;
    void *cb_mem; uint32_t cb_size; void *stack_mem; uint32_t stack_size;
    uint32_t tz_module; uint32_t reserved; } osThreadAttr_t;
#define osMutexPrioInherit 2U
#define osThreadDetached 0U
#define osPriorityLow 8
#define osPriorityNormal 24
#define osFlagsWaitAny 0U
#define osFlagsError 0x80000000U
#define osWaitForever UINT32_MAX
osMutexId_t osMutexNew(const osMutexAttr_t *);
osStatus_t osMutexAcquire(osMutexId_t, uint32_t);
osStatus_t osMutexRelease(osMutexId_t);
osThreadId_t osThreadNew(void (*)(void *), void *, const osThreadAttr_t *);
uint32_t osThreadFlagsWait(uint32_t, uint32_t, uint32_t);
uint32_t osThreadFlagsSet(osThreadId_t, uint32_t);
uint32_t osKernelGetTickCount(void);
uint32_t osKernelGetTickFreq(void);
osStatus_t osDelay(uint32_t);
void *elab_malloc(uint32_t);
void elab_free(void *);
uint32_t elab_time_ms(void);
#endif
