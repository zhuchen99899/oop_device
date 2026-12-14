"""Compile the real power policy with mocked platform/device interfaces."""
from pathlib import Path
import subprocess
import tempfile
import unittest


PORT = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef int elab_err_t;
#define ELAB_OK 0
#define ELAB_ERROR -1
#define ELAB_ERR_INVALID -8
#define ELAB_TAG(x)
static void mock_log(const char *format, ...) { (void)format; }
#define elog_info(...) mock_log(__VA_ARGS__)
#define elog_error(...) mock_log(__VA_ARGS__)
#define elog_warn(...) mock_log(__VA_ARGS__)
#define assert_name(x,n) assert(x)
#define ELAB_INIT_EXPORT(f,l)
#define EXPORT_MAX_LEVEL 0
typedef void *osThreadId_t;
typedef void *osMutexId_t;
typedef struct { const char *name; unsigned attr_bits, stack_size; int priority; } osThreadAttr_t;
typedef struct { const char *name; unsigned attr_bits; } osMutexAttr_t;
#define osThreadDetached 0
#define osPriorityLow 1
#define osMutexPrioInherit 1
#define osOK 0
#define osFlagsError 0x80000000U
#define osFlagsWaitAny 0
#define osWaitForever UINT32_MAX
typedef struct { int index; } elab_device_t;
typedef enum { ELAB_BUTTON_EVENT_PRESSED, ELAB_BUTTON_EVENT_RELEASED,
 ELAB_BUTTON_EVENT_SHORT_PRESS, ELAB_BUTTON_EVENT_DOUBLE_CLICK,
 ELAB_BUTTON_EVENT_LONG_PRESS, ELAB_BUTTON_EVENT_LONG_RELEASE } elab_button_event_type_t;
typedef struct { elab_button_event_type_t type; bool from_wakeup; } elab_button_event_t;
typedef void (*elab_button_callback_t)(elab_device_t *, const elab_button_event_t *, void *);
#define ELAB_PM_MODE_STOP 1
static elab_device_t devices[] = {{0},{1},{2},{3},{4}};
static int refs[4], resumes, suspends, requests, fail_index = -1;
static uint32_t queued;
static bool console_on;
static elab_device_t *elab_device_find(const char *name) {
 if (!strcmp(name, "power_button")) return &devices[4];
 return &devices[name[5]-'1'];
}
static int elab_device_pm_runtime_get(elab_device_t *d) {
 if (d->index == fail_index) return ELAB_ERROR;
 refs[d->index]++; return ELAB_OK;
}
static int elab_device_pm_runtime_put(elab_device_t *d) {
 assert(refs[d->index]>0); refs[d->index]--; return ELAB_OK;
}
static void bsp_console_resume(void) { console_on=true; resumes++; }
static void bsp_console_suspend(void) { console_on=false; suspends++; }
static uint32_t osThreadFlagsSet(osThreadId_t t,uint32_t f) { (void)t; queued|=f; requests++; return f; }
static uint32_t osThreadFlagsWait(uint32_t f,int o,uint32_t t) { (void)f;(void)o;(void)t;return 0; }
static osThreadId_t osThreadNew(void (*f)(void *),void *a,const osThreadAttr_t *b) { (void)f;(void)a;(void)b;return (void *)1; }
static osMutexId_t osMutexNew(const osMutexAttr_t *a) { (void)a; return (void *)2; }
static int osMutexAcquire(osMutexId_t m,uint32_t t) { (void)m;(void)t;return osOK; }
static int osMutexRelease(osMutexId_t m) { (void)m;return osOK; }
static int n32wb03x_pm_init(void) { return ELAB_OK; }
static int elab_pm_request(int m) { (void)m; return ELAB_OK; }
static int elab_button_set_callback(elab_device_t *d,elab_button_callback_t c,void *a) { (void)d;(void)c;(void)a;return ELAB_OK; }
'''

TEST = r'''
static void event(elab_button_event_type_t type, bool wake) {
 elab_button_event_t e = {type,wake}; power_button_event(NULL,&e,NULL);
}
static void check_off(void) {
 assert(power_state==POWER_STATE_OFF_SLEEP && !product_active && !console_on);
 for (int i=0;i<4;i++) assert(refs[i]==0);
}
static void check_on(void) {
 assert(power_state==POWER_STATE_ON && product_active && console_on);
 for (int i=0;i<4;i++) assert(refs[i]==1);
}
int main(void) {
 power_button_app_init(); check_on();

 /* Charge samples leave full-power operation unchanged. */
 power_button_app_charge_status(true, "constant current"); check_on();
 power_button_app_charge_status(false, "standby"); check_on();

 /* Powering off with a charger attached enters CHARGING, not sleep. */
 power_button_app_charge_status(true, "constant current");
 event(ELAB_BUTTON_EVENT_LONG_PRESS,false);
 assert(power_state==POWER_STATE_CHARGING && !product_active && console_on);
 int r=requests;
 assert(requests==r);
 event(ELAB_BUTTON_EVENT_LONG_RELEASE,false);
 assert(requests==r);

 /* A full sample keeps its phase and returns charging mode to OFF_SLEEP. */
 power_button_app_charge_status(false, "full"); check_off();
 assert(requests==r+1);
 event(ELAB_BUTTON_EVENT_LONG_PRESS,true); check_on();

 /* A full attached charger must not keep a button shutdown awake. */
 event(ELAB_BUTTON_EVENT_LONG_PRESS,false);
 check_off();
 assert(requests==r+2);
 event(ELAB_BUTTON_EVENT_LONG_RELEASE,false);
 assert(requests==r+2);
 power_button_app_charge_status(false, "full"); check_off();
 assert(requests==r+3);

 /* Charging after wake starts shell-only mode; standby returns to STOP. */
 power_button_app_charge_status(true, "constant current");
 assert(power_state==POWER_STATE_CHARGING && !product_active && console_on);
 power_button_app_charge_status(false, "standby"); check_off();
 assert(requests==r+4);

 /* The power key can promote CHARGING to ON. */
 power_button_app_charge_status(true, "constant current");
 event(ELAB_BUTTON_EVENT_LONG_PRESS,false); check_on();
 power_button_app_charge_status(false, "standby"); check_on();

 /* A failed product resume leaves the previous state intact. */
 event(ELAB_BUTTON_EVENT_LONG_PRESS,false);
 event(ELAB_BUTTON_EVENT_LONG_RELEASE,false); check_off();
 fail_index=2;
 event(ELAB_BUTTON_EVENT_LONG_PRESS,false); check_off();
 fail_index=-1;
 event(ELAB_BUTTON_EVENT_LONG_PRESS,false); check_on();
 assert(resumes>0 && suspends>0);
 return 0;
}
'''


class PowerButtonPolicyTest(unittest.TestCase):
    def test_wake_sources_and_power_cycles(self):
        app = Path(__file__).resolve().parents[4] / "app/power_button_app.c"
        with tempfile.TemporaryDirectory(prefix="xled-power-policy-") as directory:
            root = Path(directory)
            for name in ("cmsis_os.h", "elab_assert.h", "elab_button.h",
                         "elab_device.h", "elab_export.h", "elab_pm.h",
                         "n32wb03x_pm.h", "bsp.h"):
                (root / name).write_text("/* mocked by harness */\n")
            source = root / "policy.c"
            source.write_text(PORT + '\n#include "' + app.as_posix() + '"\n' + TEST)
            exe = root / "policy.exe"
            subprocess.run(["gcc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                            "-I", str(root), str(source), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True, timeout=10)


if __name__ == "__main__":
    unittest.main()
