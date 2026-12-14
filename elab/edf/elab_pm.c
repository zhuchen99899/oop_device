#include "elab_pm.h"
#include "FreeRTOS.h"
#include "task.h"

static uint32_t sleep_lock_count;

void elab_pm_lock(void)
{
    UBaseType_t irq_mask = portSET_INTERRUPT_MASK_FROM_ISR();

    configASSERT(sleep_lock_count != UINT32_MAX);
    ++sleep_lock_count;
    portCLEAR_INTERRUPT_MASK_FROM_ISR(irq_mask);
}

void elab_pm_unlock(void)
{
    UBaseType_t irq_mask = portSET_INTERRUPT_MASK_FROM_ISR();

    if (sleep_lock_count != 0U)
    {
        --sleep_lock_count;
    }
    portCLEAR_INTERRUPT_MASK_FROM_ISR(irq_mask);
}

bool elab_pm_can_sleep(void)
{
    UBaseType_t irq_mask = portSET_INTERRUPT_MASK_FROM_ISR();
    bool can_sleep = (sleep_lock_count == 0U);

    portCLEAR_INTERRUPT_MASK_FROM_ISR(irq_mask);
    return can_sleep;
}
