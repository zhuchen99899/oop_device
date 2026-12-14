# LED（状态指示器）

独立 C99 组件，无动态内存分配，不依赖 HAL、GPIO、RTOS 或设备注册框架。
应用接口是普通函数，对象只保存共享操作表指针、平台上下文和状态。
同一平台的多个 LED 共用一份 `static const led_ops_t`，仅底层设置操作通过函数指针分派。

```c
#include "led.h"

/* 放在平台适配文件中；context 携带引脚、GPIO、电平极性等信息。 */
static void board_led_set(void *context, bool state)
{
    /* 根据 context 操作硬件：state 为 true 时点亮，false 时熄灭。
     * 高低电平极性由这里处理。以下仅为接口示意。 */
    (void)context;
    (void)state;
}

static const led_ops_t board_led_ops = {
    .led_set = board_led_set,
};

int main(void)
{
    led_t led;

    /* 先初始化平台硬件，再绑定对象；初始化会熄灭 LED。
     * 实际工程可将最后一个参数替换为平台配置的地址。 */
    if (!led_init(&led, &board_led_ops, 0))
        return 1;

    led_on(&led);
    led_off(&led);
    led_set(&led, true);
    led_toggle(&led);
    return led_is_on(&led) ? 1 : 0;
}
```

将 `eKit/devices/src/led.c` 加入工程，将 `eKit/devices/include` 加入头文件搜索路径即可使用。
还需将 `eKit/ports` 加入头文件搜索路径；断言选择与配置见 [断言适配说明](../../ports/assert_readme.md)。
平台适配放在 `eKit/ports` 的对应平台目录中，组件不包含平台头文件。
共享操作表和各对象的 context 必须在对象使用期间保持有效。

`led_is_on` 返回最后一次命令的状态，不读取硬件。
底层 `led_set` 须同步完成操作，无错误返回。对象须先成功初始化，
同一对象的并发访问由调用方同步，回调不要重入同一对象。
组件内置非阻塞闪烁状态机，不依赖 RTOS、延时函数或系统时钟。

```c
/* 初始化后设置模式，设置时立即开始亮灯。 */
led_blink(&led, 100, 900); /* 亮 100 ms，灭 900 ms，循环。 */
led_set_value(&led, 3);   /* 每轮一次长闪，再短闪 3 次。 */

/* 主循环中持续调用；elapsed_ms 是距离上次更新经过的时间。 */
led_update(&led, elapsed_ms);
```

两种模式互相替换，重复设置同一模式会从头开始。
调用 `led_set`、`led_on`、`led_off` 或 `led_toggle` 会停止自动闪烁。
数值模式：长闪亮 2000 ms，短闪亮 500 ms，闪烁间隔灭 500 ms，
每轮结束灭 2000 ms；数值为 0 时只重复长闪。支持数值 0～255。

主循环可使用平台毫秒计数，但平台取时不进入组件。例如：

```c
/* board_millis() 是由应用提供的 uint32_t 毫秒计数函数。 */
uint32_t previous = board_millis();
for (;;) {
    uint32_t now = board_millis();
    uint32_t elapsed_ms = now - previous;
    previous = now;
    led_update(&status_led, elapsed_ms);
    led_update(&error_led, elapsed_ms);
    /* 处理其他任务；不要在循环中重复设置闪烁模式。 */
}
```

各对象分别保存模式与进度，同一次循环可以使用相同时间增量。
应在模式启动后建立计时基准；循环中途切换模式时，先更新到当前时间再切换。
无符号减法支持计数器回绕，前提是相邻采样间隔小于一次完整回绕周期。
也可以用固定调度周期传入时间增量，但必须反映实际经过的时间。

更新精度取决于主循环频率，建议每 1～10 ms 调用一次。
更新迟到会跳过错过的边沿，每次最多写一次最终状态，不会阻塞补闪。
`led_blink` 的亮灭时长必须都大于 0，否则返回 false 并保留原模式。

### 短接口的调用开销

`set/on/off/toggle/is_on` 和内部 `led_apply` 使用标准 C99
`static inline`，定义在头文件中。应用在独立编译单元中调用时，编译器也能看到实现，
消除短包装函数的调用层级；闪烁和数值模式的状态机保留在 `.c` 文件中。
内部 apply 只负责输出和缓存状态，set 还会停止自动模式，二者的职责保持分离。
应用不应直接调用内部 apply。

这种短接口包装方式也见于 [Zephyr GPIO 头文件](https://docs.zephyrproject.org/latest/doxygen/html/drivers_2gpio_8h_source.html)
中的 `gpio_pin_set_dt`。`inline` 是编译器提示，不保证强制展开；
发布构建建议按目标工具链选择 `-O2` 或 `-Os`，不引入编译器专属的强制内联属性。
原先 `.c` 内的静态 apply 在开启优化时也可能已经被自动内联。

本地主机 GCC 在 `-O2` 下编译独立的 on 调用入口，汇编中仅剩一次操作表间接调用，
没有 on/set/apply 包装调用；这不代表目标单片机的周期测量结果。
操作表分派用于保留跨平台、多实例能力，通常仍有一次间接调用，
只有编译器能确定具体目标时才可能进一步优化。

主机验证（在工程根目录执行）：

```sh
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I eKit/devices/include -I eKit/ports eKit/devices/src/led.c eKit/test/test_led.c -o eKit/test/test_led.exe
./eKit/test/test_led.exe
```
