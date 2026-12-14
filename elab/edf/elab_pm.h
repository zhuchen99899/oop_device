#ifndef ELAB_PM_H
#define ELAB_PM_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 系统休眠锁可嵌套，每次获取必须配对释放。 */
void elab_pm_lock(void);
void elab_pm_unlock(void);
bool elab_pm_can_sleep(void);

#ifdef __cplusplus
}
#endif

#endif
