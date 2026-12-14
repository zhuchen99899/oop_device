# eKit LED 平台适配说明

## 当前结构能支持什么

可以支持同一单片机上的多个 LED，也可以将同一份组件代码用于不同单片机、不同操作系统的工程。
组件只包含标准 C 类型，平台依赖留在 ports 中。

```c
typedef struct {
    void (*led_set)(void *context, bool state);
} led_ops_t;

struct led {
    const led_ops_t *ops;
    void *context;
    bool state;
};
```

- `ops`：相同实现的多个对象共享一份 `static const` 操作表。
- `context`：每个对象独立的引脚、GPIO 控制器、有效电平等平台数据。
- `state`：每个对象独立的最后命令状态，`true` 点亮，`false` 熄灭；不表示引脚电平。

应用层直接调用 `led_set(&led, state)`、`led_on(&led)`、`led_off(&led)`、`led_toggle(&led)`。
只有硬件操作通过 `ops->led_set` 分派，没有重复的应用方法指针。

不同单片机通常分别编译、烧录各自固件，并非在同一地址空间中共享 C 对象。
如果一个主控要操作其他单片机上的 LED，可以新增 UART/CAN/RPC 适配，
context 保存目标地址和 LED 编号，但传输、确认、超时需要另外实现。
目前同步且无错误返回的回调不能表示远端是否执行成功。

## RT-Thread：PIN 驱动适配

使用 RT-Thread 的 PIN 设备接口，BSP 必须启用并初始化对应 PIN 驱动。
`rt_pin_write` 接收物理电平，适配层负责转换 LED 的有效电平。
参见 [RT-Thread PIN 官方文档](https://www.rt-thread.io/document/site/programming-manual/device/pin/pin/)。

下面内容可放入 `eKit/ports/rtthread/port_led.c`。引脚编号由 BSP/板级代码传入，
不在通用组件中使用 STM32 专属的 `GET_PIN` 等宏。

```c
#include "led.h"
#include <rtthread.h>
#include <rtdevice.h>

typedef struct {
    rt_base_t pin;
    bool active_low;
} rtt_led_context_t;

static void rtt_led_set(void *context, bool state)
{
    const rtt_led_context_t *ctx = context;
    bool high = state != ctx->active_low;
    rt_pin_write(ctx->pin, high ? PIN_HIGH : PIN_LOW);
}

static const led_ops_t rtt_led_ops = {
    .led_set = rtt_led_set,
};

static rtt_led_context_t status_ctx;
static rtt_led_context_t error_ctx;
static led_t status_led;
static led_t error_led;

/* 在 PIN 驱动就绪后调用；两个引脚必须不同。 */
bool board_leds_init(rt_base_t status_pin, rt_base_t error_pin)
{
    status_ctx.pin = status_pin;
    status_ctx.active_low = true;
    error_ctx.pin = error_pin;
    error_ctx.active_low = false;

    rt_pin_mode(status_pin, PIN_MODE_OUTPUT);
    rt_pin_mode(error_pin, PIN_MODE_OUTPUT);
    return led_init(&status_led, &rtt_led_ops, &status_ctx)
        && led_init(&error_led, &rtt_led_ops, &error_ctx);
}

void board_status_on(void)
{
    led_on(&status_led);
}
```

两个对象共享操作表，分别持有各自的引脚和极性配置。
这里的初始化返回值只检查 eKit 绑定参数；RT-Thread 的上述 PIN 接口没有错误返回。
输出模式切换与首次关灯之间是否出现短暂电平变化取决于 BSP；有严格要求时应在板级初始化中处理。

## Zephyr：Devicetree GPIO 适配

启用 `CONFIG_GPIO=y`，在板级 Devicetree 中提供 `led0`、`led1` 两个 alias，
分别指向带 `gpios` 属性的 LED 节点。只有一个 LED 的板子可删去第二个实例。
`gpio_dt_spec` 携带控制器、引脚和极性；`gpio_pin_set_dt` 使用逻辑状态，
因此不再手动反转 `GPIO_ACTIVE_LOW`。
参见 [Zephyr GPIO 官方文档](https://docs.zephyrproject.org/latest/hardware/peripherals/gpio.html)
及 [GPIO API](https://docs.zephyrproject.org/latest/doxygen/html/group__gpio__interface.html)。

下面内容可放入 `eKit/ports/zephyr/port_led.c`。

```c
#include "led.h"
#include <errno.h>
#include <zephyr/drivers/gpio.h>

typedef struct {
    struct gpio_dt_spec gpio;
    int last_error;
} zephyr_led_context_t;

static zephyr_led_context_t status_ctx = {
    .gpio = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios),
};
static zephyr_led_context_t error_ctx = {
    .gpio = GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios),
};
static led_t status_led;
static led_t error_led;

static void zephyr_led_set(void *context, bool state)
{
    zephyr_led_context_t *ctx = context;
    ctx->last_error = gpio_pin_set_dt(&ctx->gpio, state ? 1 : 0);
}

static const led_ops_t zephyr_led_ops = {
    .led_set = zephyr_led_set,
};

static int zephyr_led_bind(led_t *led, zephyr_led_context_t *ctx)
{
    if (!gpio_is_ready_dt(&ctx->gpio))
        return -ENODEV;

    int ret = gpio_pin_configure_dt(&ctx->gpio, GPIO_OUTPUT_INACTIVE);
    if (ret < 0)
        return ret;

    if (!led_init(led, &zephyr_led_ops, ctx))
        return -EINVAL;
    /* led_init 本身不接收写入错误，需从适配上下文检查。 */
    return ctx->last_error;
}

int board_leds_init(void)
{
    int ret = zephyr_led_bind(&status_led, &status_ctx);
    if (ret < 0)
        return ret;
    return zephyr_led_bind(&error_led, &error_ctx);
}
```

`last_error` 仅用于演示当前接口如何保留平台错误，并非通用错误接口。
后续调用 `led_set` 失败时，组件仍会更新命令状态，因此 `led_is_on` 不能证明硬件已切换。
也不要让 Zephyr 原生 LED 驱动和 eKit 同时控制同一个引脚。

## eLab：复用现有 PIN 对象

本节以当前仓库代码为准：
[elab_pin.h](../../../elab/edf/normal/elab_pin.h)、
[elab_pin.c](../../../elab/edf/normal/elab_pin.c)、
[elab_device.h](../../../elab/edf/elab_device.h)。

直接复用 PIN 层，不再套一层现有 `elab_led_t`，避免重复状态和定时器。
示例中的设备名称由调用方传入，必须是 BSP 已注册的 PIN 设备。
下面内容可放入 `eKit/ports/elab/port_led.c`；工程需把仓库根目录加入头文件路径。

```c
#include "led.h"
#include "elab/edf/normal/elab_pin.h"
#include <stddef.h>

typedef struct {
    elab_device_t *pin;
    bool active_low;
} elab_led_context_t;

static void port_elab_led_set(void *context, bool state)
{
    const elab_led_context_t *ctx = context;
    elab_pin_set_status(ctx->pin, state != ctx->active_low);
}

static const led_ops_t elab_led_ops = {
    .led_set = port_elab_led_set,
};

static elab_led_context_t status_ctx;
static elab_led_context_t error_ctx;
static led_t status_led;
static led_t error_led;

static bool elab_led_bind(led_t *led, elab_led_context_t *ctx,
                          const char *pin_name, bool active_low)
{
    if (pin_name == NULL)
        return false;
    elab_device_t *pin = elab_device_find(pin_name);
    if (pin == NULL || pin->attr.type != ELAB_DEVICE_PIN)
        return false;

    ctx->pin = pin;
    ctx->active_low = active_low;
    elab_pin_set_mode(pin, PIN_MODE_OUTPUT_PP);
    return led_init(led, &elab_led_ops, ctx);
}

/* 在 eLab 设备注册完成后调用；两个名称应对应不同引脚。 */
bool board_leds_init(const char *status_pin_name, const char *error_pin_name)
{
    return elab_led_bind(&status_led, &status_ctx, status_pin_name, true)
        && elab_led_bind(&error_led, &error_ctx, error_pin_name, false);
}
```

当前 eLab 的 `elab_pin_set_status` 是 `void` 接口：底层成功时才更新其缓存，
但没有向上返回错误；`elab_pin_set_mode` 也未向调用者返回底层配置错误。
所以此处绑定成功同样不代表硬件初始化、写入必然成功。

## 工程组织与使用约定

以上是三个独立的适配示例，尚未作为平台源文件加入构建；按目标平台选择一个。
相同的 `board_leds_init` 名称用于展示各工程入口，不应将三段代码一起编译。
RT-Thread 与 eLab 的引脚模式名称也存在重叠，避免在同一源文件中混用平台头文件。

建议目录：

```text
eKit/
  devices/include/led.h
  devices/src/led.c
  devices/doc/led_readme.md
  devices/doc/port_led.md
  ports/rtthread/port_led.c    # 目标工程按示例落地
  ports/zephyr/port_led.c
  ports/elab/port_led.c
```

组件源码在三种平台保持一致，平台工程只增加自己的适配文件和头文件路径。
ops 和 context 的存储期须覆盖对象使用期；示例使用静态变量，避免悬空指针。
同一 LED 对象的多线程访问须由调用方串行化，`led_toggle` 不是原子操作。
多个对象不应独立管理同一物理引脚，否则各自缓存的状态可能不一致。

目前不必为了移植增加组件方法表或继承框架。若以后需要硬件错误传播，
可另行将底层回调与公共设置接口改为返回错误码，并仅在成功时更新状态；
底层适配仍保持单一 `led_set` 回调。

### 无 RTOS 的闪烁调度

组件现在内置模式和时间进度：`led_blink(&led, on_ms, off_ms)` 设置周期闪烁，
`led_set_value(&led, value)` 设置一长闪加 value 次短闪。
这些模式设置一次即可，由主循环持续调用 `led_update(&led, elapsed_ms)` 推进。
底层回调和上述三种平台的绑定方式无需变化。

主循环可以从板级毫秒计数计算增量，也可以由已有循环调度器提供实际增量；
组件自身不读取时钟、不等待、不创建线程或定时器。
对多个对象分别调用 update，状态彼此独立。周期过长导致错过的闪烁边沿会被跳过，
因此主循环应足够频繁，建议 1～10 ms 更新一次。
完整模式时序和主循环示例参见 [LED 使用说明](led_readme.md)。

验证范围：接口形状对照了官方文档和本仓库 eLab 源码；这些是适配参考，
尚未在 RT-Thread、Zephyr 或 eLab 的目标板工具链上编译、烧录验证。
