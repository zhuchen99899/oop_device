# LED0 / LED1 应用

两盏灯都为低电平点亮：逻辑 on 输出低，off 输出高。启动默认熄灭。

| 应用 ID | Shell ID | 板级 LED 名称 | 当前板卡引脚 |
| --- | --- | --- | --- |
| `LED_APP_LED0` | 0 | `led0` | PB5 |
| `LED_APP_LED1` | 1 | `led1` | PE5 |

## 初始化与所有权

`elab_run()` 已有的初始化导出机制按顺序执行：

1. BSP 初始化 HAL 和系统时钟。
2. `EXPORT_DRVIVER`：drv_pin.c 开启 GPIOB/GPIOE 时钟，先写高电平，再配置推挽输出，注册 EDF PIN。
3. `EXPORT_DEVICE` 阶段由 `board_led.c` 和 `board_button.c` 通过 eKit 的 EDF 适配绑定板载 LED 和按键。
4. `EXPORT_APP` 阶段执行 `main.c` 中的 `app_init()`，通过
   `osThreadNew(led_app_entry, NULL, &led_task_attr)` 创建 LED 任务。
5. `led_app_entry()` 先调用 `led_app_init()` 绑定 LED 并创建命令队列，
   再初始化线程计时状态，进入消息循环。

在队列就绪前，`ledctl` 返回 `-1`，C 接口返回 `false`。

eKit LED 仍是独立组件对象，没有新增通用设备管理框架，也没有套用 EDF 的 elab_led。
`board_led_find()` 仅用于初始化时绑定板级对象。运行后由 LED 任务独占访问两只对象，
其他任务不直接调用 led_set/update 或操作对应 GPIO。
`led_app_t` 保存两个 LED 对象引用和命令队列。队列的控制块和消息缓冲区静态分配。
时间换算状态由 LED 线程局部保存。

## 从其他任务控制

`led_app_post()` 接收 `led_app_command_t`，按值复制命令到队列。
`id` 指定目标 LED，`cmd` 决定读取 `args` 中的哪个字段。

| `cmd` | `args` |
| --- | --- |
| `LED_APP_CMD_SET` | `state` 为开关状态 |
| `LED_APP_CMD_TOGGLE` | 无参数 |
| `LED_APP_CMD_BLINK` | `blink.on_ms` 和 `blink.off_ms` 为亮灭时长 |
| `LED_APP_CMD_VALUE` | `value` 为每组短闪次数 |

例如，按键轮询确认一次按下后，可以提交翻转命令。

```c
const led_app_command_t command = {
    .cmd = LED_APP_CMD_TOGGLE,
    .id = LED_APP_LED0,
};
bool accepted = led_app_post(&command);
```

也可以通过以下便捷函数提交到同一队列。

```c
#include "led_app.h"

/* 在 LED 任务开始运行后调用，并检查每次返回值。 */
bool accepted = led_app_set(LED_APP_LED0, true);
accepted = led_app_blink(LED_APP_LED1, 100, 900);
accepted = led_app_set_value(LED_APP_LED0, 3);
accepted = led_app_toggle(LED_APP_LED1);
accepted = led_app_set(LED_APP_LED0, false);
(void)accepted;
```

上述为不同命令用法示例；连续执行时，后面的命令会替换前面的模式。
API 非阻塞，true 表示命令已入队，LED 任务随后执行。命令或 ID 无效、闪烁时长为零、
任务尚未就绪或队列已满时返回 false，由调用者决定稍后重试或丢弃。
接口面向任务上下文，不提供中断调用约定。初始化过程中创建队列/任务失败会触发断言。

任务最多等待约 10 ms，依据实际 RTOS tick 增量推进两只 LED，
不假设一个 tick 等于 1 ms，并保留不足 1 ms 的余数。处理每条命令前先推进旧模式，
再应用新设置，避免将旧时间错误地算入新模式。持续收到命令时也会更新灯的时间。
tick 无符号减法支持回绕，前提是任务两次更新间隔小于一次完整 tick 回绕周期。
RTOS 调度延迟可能使输出边沿迟到，组件不集中补闪。

## 板载按键

| 按键 | GPIO | 控制 |
| --- | --- | --- |
| KEY0 | PE4 | 翻转 LED0 |
| KEY1 | PE3 | 翻转 LED1 |

`board_button.c` 通过 eKit 的 `port_button_bind()` 绑定板级引脚，
配置上拉输入并把低电平转换为逻辑按下。`main.c` 中的 `app_init()` 调用
`key_app_start()`，按逻辑名称取得两个 eKit 按键对象并启动周期软件定时器。
定时器约每 5 ms 调用 `button_update()`，传入实际经过的毫秒数，由 eKit 完成 20 ms 消抖，
然后用 `button_take_events()` 读取并清除事件。
应用逐个用 `switch` 分发事件，处理 `BUTTON_EVENT_PRESS` 时向 LED 队列提交一次翻转。
队列尚未就绪或已满时，在后续扫描中重试。

扫描运行在 FreeRTOS 定时器服务任务中。通过 `button_attach()` 注册的回调会随
`button_update()` 同步执行。回调里的耗时操作会推迟后续扫描和其他软件定时器，
可用非阻塞投递把耗时处理交给业务线程。

## Shell 操作

`ledctl id mode arg1 arg2`，四个参数都需要提供。

```text
ledctl 0 1 0 0       # LED0 常亮
ledctl 1 0 0 0       # LED1 熄灭
ledctl 0 2 0 0       # LED0 翻转
ledctl 1 3 100 900   # LED1 亮100ms、灭900ms
ledctl 0 4 3 0       # LED0 每轮一长闪、三短闪
```

模式 0/1/2/3/4 分别为 off/on/toggle/blink/value；返回 0 表示入队成功，-1 表示失败。
Shell 将数字参数转换成 `led_app_command_t`，通过 `led_app_post()` 入队。

## 构建与验证

CMake 和 Keil 工程均已加入源文件、包含路径和 `CONFIG_EKIT_ASSERT_ELAB=1`。

```sh
cmake -S project/stm32f103zet6/usr -B project/stm32f103zet6/usr/build_led -G "MinGW Makefiles"
cmake --build project/stm32f103zet6/usr/build_led --parallel 6
```

ARM GCC 已完成编译和链接，产物位于 build_led/output。
板级主机集成测试在 [`usr/test/test_led_board.c`](../test/test_led_board.c)，
用替身模拟 HAL、设备注册表和 CMSIS 调度，覆盖 KEY0/KEY1 到 LED0/LED1 的映射、
消抖、长按、队列满时的重试、LED 模式和 tick 换算/回绕。
`usr/test/support` 是主机测试专用的头文件目录。

从仓库根目录用主机 GCC 编译运行。

```sh
gcc -std=c99 -Wall -Wextra -Werror -DCONFIG_EKIT_ASSERT_ELAB=1 \
    -I. -Iproject/stm32f103zet6/usr/test/support -Iproject/stm32f103zet6/usr \
    -Iproject/stm32f103zet6/usr/driver -IeKit/devices/include \
    -IeKit/ports -IeKit/ports/elab -Ielab/3rd/Shell \
    project/stm32f103zet6/usr/test/test_led_board.c \
    eKit/devices/src/button.c eKit/devices/src/led.c \
    eKit/ports/elab/port_led.c eKit/ports/elab/port_button.c \
    elab/edf/normal/elab_pin.c -o test_led_board.exe
./test_led_board.exe
```

未烧录硬件，Keil 工程仅检查了 XML 和源文件路径，尚未通过 Keil 编译。
