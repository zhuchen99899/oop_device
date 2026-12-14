# Light

可设置亮度的跨平台灯组件。支持亮度设置、开关、翻转、周期闪烁和长短闪数值模式。
无 RTOS、GPIO、PWM、系统时钟或动态内存依赖；断言复用 `EKIT_ASSERT`。

## 对象与底层接口

```c
typedef struct {
    void (*light_set)(void *context, uint8_t brightness);
} light_ops_t;
```

亮度统一使用整数百分比 0～100，0 表示熄灭，100 表示满亮度。
平台负责 PWM 分辨率转换、有效电平极性，以及按需进行伽马校正。
百分比是逻辑亮度命令，不保证与人眼感知亮度呈线性关系。
回调须同步完成，无错误返回；get 接口返回最后命令值，不读取硬件。

```c
#include "light.h"

/* 板级工程提供，负责操作对应的 PWM 或其他调光设备。 */
extern void board_set_brightness(void *context, uint8_t brightness);

static const light_ops_t light_ops = {
    .light_set = board_set_brightness,
};
static light_t status_light;

bool app_light_init(void *pwm_context)
{
    /* 平台先配置 PWM 引脚和定时器，再调用组件初始化。 */
    return light_init(&status_light, &light_ops, pwm_context);
}

void app_light_start(void)
{
    (void)light_set(&status_light, 40); /* 常亮 40%。 */
    (void)light_blink(&status_light, 100, 900); /* 40% 亮 / 0% 灭。 */
}

void app_light_update(uint32_t elapsed_ms)
{
    light_update(&status_light, elapsed_ms);
}
```

多个对象可以共用一份操作表，分别传入独立 context。context 可为 NULL，
前提是回调支持。操作表和 context 的生命周期必须覆盖对象使用期。

## 亮度与模式

| 接口 | 行为 |
| --- | --- |
| `light_init` | 立即输出 0，记住默认开灯亮度 100%；非法参数返回 false，不操作硬件 |
| `light_set(light, 1..100)` | 记住亮度并常亮，停止自动模式，返回 true |
| `light_set(light, 0)` | 熄灭并停止自动模式，保留上次非零亮度 |
| `light_set(light, 101..255)` | 返回 false，亮度和模式均不改变 |
| `light_on` | 以记住的亮度常亮，停止自动模式 |
| `light_off` | 熄灭，停止自动模式，保留亮度 |
| `light_toggle` | 翻转当前亮灭状态，停止自动模式 |
| `light_blink` | 按指定毫秒亮灭循环，立即从亮开始；零时长返回 false，保留原模式 |
| `light_set_value` | 每轮一次长闪，再短闪 value 次；立即从长闪开始 |
| `light_update` | 使用实际经过的毫秒数推进当前模式 |
| `light_get_brightness` | 最后输出亮度；闪烁的灭阶段返回 0 |
| `light_is_on` | 最后输出亮度是否非零 |

初始化后的首次 on/blink/value 使用 100%；调用 `light_set(..., 40)` 后，
后续 on/blink/value 使用 40%。设置亮度与 LED 的手动 set 语义一致，会退出自动模式；
若要以新亮度闪烁，先 set 新亮度，再 blink。
本版不实现渐变、呼吸灯或多通道颜色。

## 复用 LED 状态机

light 内部组合 `led_t`，LED 的逻辑亮状态映射为记住的非零亮度，灭状态映射为 0。
因此闪烁和数值模式的计时只维护一份实现，所有规则与 LED 一致：

- 长闪亮 2000 ms，短闪亮 500 ms，闪间灭 500 ms，轮末灭 2000 ms。
- value 支持 0～255；0 表示只重复长闪。
- 重复设置模式会从头开始；手动 set/on/off/toggle 退出模式。
- 迟到更新跳过错过的边沿，每次最多输出一次最终亮度，不阻塞补闪。
- 亮灭周期求和采用 64 位，支持两个 UINT32_MAX 毫秒时长。

公共短接口使用 `static inline`，LED 状态机保留在 `led.c`。
相较直接使用 LED，组合增加一层逻辑亮灭到亮度的回调桥接；这层间接调用
不保证被编译器消除。如有严格周期预算，应使用目标编译器检查或测量。

**初始化后的 light 对象不能直接复制或移动**，内部 context 指向对象自身。
应在最终存储地址初始化，例如静态对象或应用结构体中的固定成员。
不要直接修改其内嵌 led 或其他内部字段；通过 light 接口操作。

## 调度、并发与构建

主循环、任务或 workqueue 中持续调用 update，不需要为每盏灯单独创建任务。
建议每 1～10 ms 更新；实际输出边沿精度取决于调用频率。
时间增量计算与 [LED 使用说明](led_readme.md) 一致。
同一对象的访问必须串行化；组件不提供内部锁。RTOS 下可由一个任务管理多个 light，
其他任务通过消息队列发送命令。PWM 适配能否在中断执行由具体平台决定。

工程必须同时编译 `eKit/devices/src/light.c` 和 `eKit/devices/src/led.c`，
包含路径添加 `eKit/devices/include`、`eKit/ports`。
断言后端配置见 [断言说明](../../ports/assert_readme.md)。

主机验证（仓库根目录）：

```sh
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I eKit/devices/include -I eKit/ports eKit/devices/src/led.c eKit/devices/src/light.c eKit/test/test_light.c -o eKit/test/test_light.exe
./eKit/test/test_light.exe
```

测试覆盖亮度上下界、关灯记忆、翻转、闪烁、数值模式、无效参数保持原状态、
多实例、大时间增量、长周期和断言失败路径。尚未在目标板验证 PWM 输出。
