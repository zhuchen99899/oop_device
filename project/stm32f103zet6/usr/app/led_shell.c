#include "led_app.h"
#include "shell.h"

/* ledctl <0=LED0,1=LED1> <0=off,1=on,2=toggle,3=blink,4=value> <arg1> <arg2> */
static int ledctl(int id, int mode, int first, int second)
{
    if (id < 0 || id >= LED_APP_COUNT)
        return -1;

    led_app_command_t command = {.id = (led_app_id_t)id};
    switch (mode)
    {
    case 0:
    case 1:
        command.cmd = LED_APP_CMD_SET;
        command.args.state = mode == 1;
        break;
    case 2:
        command.cmd = LED_APP_CMD_TOGGLE;
        break;
    case 3:
        if (first <= 0 || second <= 0)
            return -1;
        command.cmd = LED_APP_CMD_BLINK;
        command.args.blink.on_ms = (uint32_t)first;
        command.args.blink.off_ms = (uint32_t)second;
        break;
    case 4:
        if (first < 0 || first > 255)
            return -1;
        command.cmd = LED_APP_CMD_VALUE;
        command.args.value = (uint8_t)first;
        break;
    default: return -1;
    }
    return led_app_post(&command) ? 0 : -1;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_FUNC),
                 ledctl, ledctl, "ledctl id mode arg1 arg2: off/on/toggle/blink/value");
