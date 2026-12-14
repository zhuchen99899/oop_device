#include "board_button.h"
#include "port_button.h"
#include "elab/common/elab_export.h"
#include <string.h>

typedef struct
{
    const char *name;
    const char *pin_name;
    button_t button;
    port_button_context_t context;
    bool ready;
} board_button_t;

static board_button_t board_buttons[] = {
    {.name = "key0", .pin_name = "pin_pe4"},
    {.name = "key1", .pin_name = "pin_pe3"},
};

static void board_buttons_register(void)
{
    static const button_config_t config = {
        .debounce_ms = 20,
        .long_press_ms = 1000,
    };

    for (size_t i = 0; i < sizeof(board_buttons) / sizeof(board_buttons[0]); ++i)
    {
        board_button_t *device = &board_buttons[i];
        device->ready = port_button_bind(&device->button, &device->context,
                                         device->pin_name, true, &config);
        EKIT_ASSERT(device->ready);
    }
}
INIT_EXPORT(board_buttons_register, EXPORT_DEVICE);

button_t *board_button_find(const char *name)
{
    if (name == NULL)
        return NULL;
    for (size_t i = 0; i < sizeof(board_buttons) / sizeof(board_buttons[0]); ++i)
        if (board_buttons[i].ready && strcmp(name, board_buttons[i].name) == 0)
            return &board_buttons[i].button;
    return NULL;
}
