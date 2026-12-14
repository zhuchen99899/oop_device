#include "stm32f1xx_hal.h"
#include "elab/edf/normal/elab_pin.h"
#include "elab/common/elab_export.h"
#include "ekit_assert.h"

typedef struct
{
    GPIO_TypeDef *port;
    uint16_t pin;
    bool led_output;
} stm32_pin_context_t;

static stm32_pin_context_t pb5_context = {GPIOB, GPIO_PIN_5, true};
static stm32_pin_context_t pe5_context = {GPIOE, GPIO_PIN_5, true};
static stm32_pin_context_t pe4_context = {GPIOE, GPIO_PIN_4, false};
static stm32_pin_context_t pe3_context = {GPIOE, GPIO_PIN_3, false};
static elab_pin_t pin_pb5;
static elab_pin_t pin_pe5;
static elab_pin_t pin_pe4;
static elab_pin_t pin_pe3;

static elab_err_t pin_init(elab_pin_t *self)
{
    const stm32_pin_context_t *context = self->super.user_data;
    GPIO_InitTypeDef init = {0};
    if (context->port == GPIOB)
        __HAL_RCC_GPIOB_CLK_ENABLE();
    else if (context->port == GPIOE)
        __HAL_RCC_GPIOE_CLK_ENABLE();
    else
        return ELAB_ERR_INVALID;

    if (!context->led_output)
        return ELAB_OK;

    /* Preload OFF before enabling output, avoiding an initial low pulse. */
    HAL_GPIO_WritePin(context->port, context->pin, GPIO_PIN_SET);
    init.Pin = context->pin;
    init.Mode = GPIO_MODE_OUTPUT_PP;
    init.Pull = GPIO_NOPULL;
    init.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(context->port, &init);
    return ELAB_OK;
}

static elab_err_t pin_set_mode(elab_pin_t *self, uint8_t mode)
{
    const stm32_pin_context_t *context = self->super.user_data;
    GPIO_InitTypeDef init = {0};
    init.Pin = context->pin;
    init.Speed = GPIO_SPEED_FREQ_LOW;
    init.Pull = GPIO_NOPULL;
    switch (mode)
    {
    case PIN_MODE_INPUT: init.Mode = GPIO_MODE_INPUT; break;
    case PIN_MODE_INPUT_PULLUP:
        init.Mode = GPIO_MODE_INPUT;
        init.Pull = GPIO_PULLUP;
        break;
    case PIN_MODE_INPUT_PULLDOWN:
        init.Mode = GPIO_MODE_INPUT;
        init.Pull = GPIO_PULLDOWN;
        break;
    case PIN_MODE_OUTPUT_PP: init.Mode = GPIO_MODE_OUTPUT_PP; break;
    case PIN_MODE_OUTPUT_OD: init.Mode = GPIO_MODE_OUTPUT_OD; break;
    default: return ELAB_ERR_INVALID;
    }
    HAL_GPIO_Init(context->port, &init);
    return ELAB_OK;
}

static elab_err_t pin_get_status(elab_pin_t *self, bool *status)
{
    const stm32_pin_context_t *context = self->super.user_data;
    if (status == NULL)
        return ELAB_ERR_INVALID;
    *status = HAL_GPIO_ReadPin(context->port, context->pin) == GPIO_PIN_SET;
    return ELAB_OK;
}

static elab_err_t pin_set_status(elab_pin_t *self, bool status)
{
    const stm32_pin_context_t *context = self->super.user_data;
    HAL_GPIO_WritePin(context->port, context->pin,
                      status ? GPIO_PIN_SET : GPIO_PIN_RESET);
    return ELAB_OK;
}

static const elab_pin_ops_t pin_ops = {
    .init = pin_init,
    .set_mode = pin_set_mode,
    .get_status = pin_get_status,
    .set_status = pin_set_status,
};

static void board_pins_register(void)
{
    elab_pin_register(&pin_pb5, "pin_pb5", &pin_ops, &pb5_context);
    elab_pin_register(&pin_pe5, "pin_pe5", &pin_ops, &pe5_context);
    elab_pin_register(&pin_pe4, "pin_pe4", &pin_ops, &pe4_context);
    elab_pin_register(&pin_pe3, "pin_pe3", &pin_ops, &pe3_context);
}
INIT_EXPORT(board_pins_register, EXPORT_DRVIVER);
