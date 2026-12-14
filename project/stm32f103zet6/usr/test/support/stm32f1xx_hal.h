/* GPIO test double for the STM32F103ZET6 host integration test. */
#ifndef TEST_STM32_HAL_H
#define TEST_STM32_HAL_H
#include <stdint.h>
typedef struct
{
    uint16_t output;
    uint16_t input;
    uint16_t pullup_inputs;
    unsigned int clock;
    unsigned int configured;
} GPIO_TypeDef;
typedef struct { uint32_t Pin, Mode, Pull, Speed; } GPIO_InitTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
extern GPIO_TypeDef test_gpio_b, test_gpio_e;
#define GPIOB (&test_gpio_b)
#define GPIOE (&test_gpio_e)
#define GPIO_PIN_5 (1u << 5)
#define GPIO_PIN_4 (1u << 4)
#define GPIO_PIN_3 (1u << 3)
#define GPIO_MODE_OUTPUT_PP 1u
#define GPIO_MODE_OUTPUT_OD 2u
#define GPIO_MODE_INPUT 3u
#define GPIO_NOPULL 0u
#define GPIO_PULLUP 1u
#define GPIO_PULLDOWN 2u
#define GPIO_SPEED_FREQ_LOW 1u
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)(test_gpio_b.clock = 1))
#define __HAL_RCC_GPIOE_CLK_ENABLE() ((void)(test_gpio_e.clock = 1))
void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *init);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin);
#endif
