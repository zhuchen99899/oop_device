#include "board_led.h"
#include "port_led.h"
#include "elab/common/elab_export.h"
#include <string.h>

typedef struct
{
    const char *name;
    const char *pin_name;
    led_t led;
    port_led_elab_context_t context;
    bool ready;
} board_led_t;

static board_led_t board_leds[] = {
    {.name = "led0", .pin_name = "pin_pb5"},
    {.name = "led1", .pin_name = "pin_pe5"},
};

static void board_leds_register(void)
{
    size_t i;
    for (i = 0; i < sizeof(board_leds) / sizeof(board_leds[0]); ++i)
    {
        board_led_t *device = &board_leds[i];
        device->ready = port_led_elab_bind(&device->led, &device->context,
                                          device->pin_name, true);
        EKIT_ASSERT(device->ready);
    }
}
INIT_EXPORT(board_leds_register, EXPORT_DEVICE);

led_t *board_led_find(const char *name)
{
    size_t i;
    if (name == NULL)
        return NULL;
    for (i = 0; i < sizeof(board_leds) / sizeof(board_leds[0]); ++i)
        if (board_leds[i].ready && strcmp(name, board_leds[i].name) == 0)
            return &board_leds[i].led;
    return NULL;
}
