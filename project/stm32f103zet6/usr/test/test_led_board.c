/* Exercise real board driver/app code with simulated GPIO and CMSIS queue. */
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <string.h>
#include "../driver/drv_pin.c"
#include "../driver/board_led.c"
#include "../driver/board_button.c"
#include "../app/led_app.c"
#include "../app/led_shell.c"
#include "../app/key_app.c"

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); exit(1); \
} } while (0)

GPIO_TypeDef test_gpio_b, test_gpio_e;
static elab_device_t *devices[4];
static unsigned int device_count;
static led_app_command_t *queue;
static unsigned int queued, queue_head, queue_count;
static uint32_t tick;
static jmp_buf led_worker_exit;
static osTimerFunc_t key_timer_callback;
static void *key_timer_argument;
static bool key_timer_running;
static bool reject_timer_start = true;

static unsigned int check_worker(unsigned int phase);

void _assert(const char *expression, uint32_t id, const char *file, uint32_t line)
{
    (void)id;
    fprintf(stderr, "native assertion: %s at %s:%lu\n", expression, file,
            (unsigned long)line);
    exit(1);
}

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *init)
{
    CHECK(port->clock);
    if (init->Mode == GPIO_MODE_INPUT)
    {
        CHECK(port == GPIOE && (init->Pin == GPIO_PIN_4 || init->Pin == GPIO_PIN_3));
        CHECK(init->Pull == GPIO_PULLUP);
        port->pullup_inputs |= init->Pin;
        port->input |= init->Pin;
    }
    else
    {
        CHECK(init->Mode == GPIO_MODE_OUTPUT_PP && init->Pin == GPIO_PIN_5);
        CHECK((port->output & GPIO_PIN_5) != 0); /* OFF preloaded before output. */
    }
    ++port->configured;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{
    CHECK(port->clock);
    CHECK(pin == GPIO_PIN_5);
    if (state == GPIO_PIN_SET)
        port->output |= pin;
    else
        port->output &= (uint16_t)~pin;
}

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin)
{
    uint16_t state = pin == GPIO_PIN_5 ? port->output : port->input;
    return (state & pin) != 0 ? GPIO_PIN_SET : GPIO_PIN_RESET;
}

void elab_device_register(elab_device_t *device, elab_device_attr_t *attr)
{
    CHECK(device_count < sizeof(devices) / sizeof(devices[0]));
    device->attr = *attr;
    devices[device_count++] = device;
}

elab_device_t *elab_device_find(const char *name)
{
    unsigned int i;
    for (i = 0; i < device_count; ++i)
        if (strcmp(devices[i]->attr.name, name) == 0)
            return devices[i];
    return NULL;
}

uint32_t osKernelGetTickCount(void) { return tick; }
uint32_t osKernelGetTickFreq(void) { return 1000; }

osMessageQueueId_t osMessageQueueNew(uint32_t count, uint32_t size,
                                     const osMessageQueueAttr_t *attr)
{
    CHECK(attr != NULL && attr->cb_mem != NULL && attr->cb_size == sizeof(cmsis_queue_control_t));
    CHECK(attr->mq_mem != NULL && attr->mq_size == count * size);
    CHECK(strcmp(attr->name, "led_commands") == 0);
    CHECK(count == LED_QUEUE_DEPTH && size == sizeof(queue[0]));
    queue = attr->mq_mem;
    ++queue_count;
    return (osMessageQueueId_t)queue;
}

void osThreadExit(void)
{
    abort();
}

osTimerId_t osTimerNew(osTimerFunc_t func, osTimerType_t type, void *argument,
                       const osTimerAttr_t *attr)
{
    CHECK(func != NULL && key_timer_callback == NULL);
    CHECK(type == osTimerPeriodic && strcmp(attr->name, "key_poll") == 0);
    key_timer_callback = func;
    key_timer_argument = argument;
    return &key_timer_running;
}

osStatus_t osTimerStart(osTimerId_t timer_id, uint32_t ticks)
{
    CHECK(timer_id == &key_timer_running && ticks == 5 && !key_timer_running);
    if (reject_timer_start)
    {
        reject_timer_start = false;
        return osErrorResource;
    }
    key_timer_running = true;
    return osOK;
}

osStatus_t osMessageQueuePut(osMessageQueueId_t id, const void *message,
                             uint8_t priority, uint32_t timeout)
{
    CHECK(id == (osMessageQueueId_t)queue && priority == 0 && timeout == 0);
    if (queued == LED_QUEUE_DEPTH)
        return osErrorResource;
    memcpy(&queue[(queue_head + queued) % LED_QUEUE_DEPTH], message, sizeof(queue[0]));
    ++queued;
    return osOK;
}

osStatus_t osMessageQueueGet(osMessageQueueId_t id, void *message,
                             uint8_t *priority, uint32_t timeout)
{
    static unsigned int phase, iterations;
    CHECK(id == (osMessageQueueId_t)queue && priority == NULL);
    CHECK(timeout == 10);
    /* Check the previous iterations before supplying the next queue result. */
    if (iterations == 0)
        iterations = check_worker(phase++);
    --iterations;
    tick += timeout;
    if (queued == 0)
        return osErrorTimeout;
    memcpy(message, &queue[queue_head], sizeof(queue[0]));
    queue_head = (queue_head + 1) % LED_QUEUE_DEPTH;
    --queued;
    return osOK;
}

static void fire_key_timer(uint32_t elapsed_ticks)
{
    CHECK(key_timer_running);
    tick += elapsed_ticks;
    key_timer_callback(key_timer_argument);
}

static void start_key_timer(void)
{
    CHECK(!key_app_start());
    CHECK(key_app_start());
    CHECK(key_app_start());
    CHECK(test_gpio_e.pullup_inputs == (GPIO_PIN_4 | GPIO_PIN_3));

    fire_key_timer(25);
    CHECK(queued == 0);
}

static void press_key0(void)
{
    test_gpio_e.input &= (uint16_t)~GPIO_PIN_4;
    fire_key_timer(5);
    fire_key_timer(5);
    test_gpio_e.input |= GPIO_PIN_4;
    fire_key_timer(5);
    fire_key_timer(20);
    CHECK(queued == 0); /* Bouncing KEY0 produced no command. */

    test_gpio_e.input &= (uint16_t)~GPIO_PIN_4;
    fire_key_timer(5);
    fire_key_timer(20);
    fire_key_timer(1000);
    CHECK(queued == 1); /* Holding KEY0 produces only one toggle. */
}

static void press_key1_with_full_queue(void)
{
    test_gpio_e.input |= GPIO_PIN_4;
    for (unsigned int i = 0; i < LED_QUEUE_DEPTH; ++i)
        CHECK(led_app_toggle(LED_APP_LED0));
    test_gpio_e.input &= (uint16_t)~GPIO_PIN_3;
    fire_key_timer(5);
    fire_key_timer(20);
    CHECK(queued == LED_QUEUE_DEPTH);
}

static void post_initial_commands(void)
{
    led_app_command_t command = {.id = LED_APP_LED1};

    CHECK(queue_count == 1);
    CHECK(!led_app_post(NULL));
    CHECK(!led_app_post(&command)); /* Zero is not a valid command. */
    CHECK(!led_app_set((led_app_id_t)-1, true));
    CHECK(!led_app_set(LED_APP_COUNT, true));
    CHECK(!led_app_blink(LED_APP_LED0, 0, 100));
    CHECK(ledctl(LED_APP_LED0, 3, 100, -1) == -1);
    CHECK(ledctl(LED_APP_LED1, 4, 256, 0) == -1);
    CHECK(queued == 0);
    CHECK(ledctl(LED_APP_LED0, 3, 100, 100) == 0);
    command.cmd = LED_APP_CMD_VALUE;
    command.args.value = 1;
    CHECK(led_app_post(&command));
    command.args.value = 2;
    CHECK(test_gpio_b.output == GPIO_PIN_5); /* Enqueue does not touch GPIO. */
}

static unsigned int check_worker(unsigned int phase)
{
    switch (phase)
    {
    case 0:
        post_initial_commands();
        return 1;
    case 1:
        CHECK(test_gpio_b.output == 0 && test_gpio_e.output == GPIO_PIN_5);
        return 1;
    case 2:
        CHECK(test_gpio_e.output == 0);
        CHECK(app.leds[LED_APP_LED1]->value == 1); /* Queue owns a copy. */
        return 9;
    case 3:
        CHECK(test_gpio_b.output == GPIO_PIN_5 && test_gpio_e.output == 0);
        CHECK(led_app_set(LED_APP_LED0, true));
        return 1;
    case 4:
        CHECK(test_gpio_b.output == 0);
        return 50;
    case 5:
        CHECK(test_gpio_b.output == 0); /* Manual command cancelled blink. */
        CHECK(led_app_toggle(LED_APP_LED0));
        return 1;
    case 6:
        CHECK(test_gpio_b.output == GPIO_PIN_5);
        for (unsigned int i = 0; i < LED_QUEUE_DEPTH; ++i)
            CHECK(led_app_toggle(LED_APP_LED0));
        CHECK(!led_app_toggle(LED_APP_LED1)); /* Queue-full is reported. */
        return LED_QUEUE_DEPTH;
    case 7:
        CHECK(test_gpio_b.output == GPIO_PIN_5);
        start_key_timer();
        CHECK(led_app_set(LED_APP_LED1, false));
        return 1;
    case 8:
        press_key0();
        return 1;
    case 9:
        CHECK(test_gpio_b.output == 0 && test_gpio_e.output == GPIO_PIN_5);
        press_key1_with_full_queue();
        return LED_QUEUE_DEPTH;
    case 10:
        fire_key_timer(5);
        CHECK(queued == 1); /* KEY1 is retried once the queue is available. */
        return 1;
    case 11:
        CHECK(test_gpio_b.output == 0 && test_gpio_e.output == 0);
        longjmp(led_worker_exit, 1);
    default:
        abort();
    }
}

int main(void)
{
    CHECK(!led_app_set(LED_APP_LED0, true));
    board_pins_register();
    CHECK(device_count == 4);
    CHECK(test_gpio_b.output == GPIO_PIN_5 && test_gpio_e.output == GPIO_PIN_5);
    board_leds_register();
    CHECK(board_led_find("led0") != NULL && board_led_find("led1") != NULL);
    CHECK(board_led_find("unknown") == NULL);
    CHECK(board_button_find("key0") == NULL);
    board_buttons_register();
    CHECK(board_button_find("key0") != NULL && board_button_find("key1") != NULL);
    CHECK(board_button_find("unknown") == NULL);
    CHECK(queue_count == 0);
    CHECK(!led_app_toggle(LED_APP_LED0));
    if (setjmp(led_worker_exit) == 0)
        led_app_entry(NULL);

    /* Tick wrap and fractional ticks: update uses actual elapsed milliseconds. */
    led_task_timing_t led_timing = {.frequency = 2000, .previous_tick = UINT32_MAX};
    tick = 0;
    led_poll(&app, &led_timing);
    CHECK(led_timing.remainder == 1000);
    tick = 1;
    led_poll(&app, &led_timing);
    CHECK(led_timing.remainder == 0);
    return 0;
}
