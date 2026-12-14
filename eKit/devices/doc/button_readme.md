# Button

跨平台按键组件：独立对象、双向消抖、按下/释放/单击/双击/连续按下/长按开始/长按保持事件。
不依赖 RTOS、GPIO 库、系统时钟、动态内存或全局对象链表。
基础时间驱动方式与 LED 相同，但按键必须规律采样，不能还原遗漏的输入变化。

## 接口与适配

底层只需实现 `bool button_read(void *context)`，返回逻辑按下状态：
`true` 为按下，`false` 为释放。GPIO 引脚、输入模式、上下拉和有效电平由平台处理。
相同实现的多个对象共享一份 `static const button_ops_t`；context 分别指向各自配置。

```c
#include "button.h"

/* 板级代码提供此函数，将引脚电平转换为逻辑按下状态。 */
extern bool board_key_is_pressed(void *context);

static const button_ops_t key_ops = {
    .button_read = board_key_is_pressed,
};

static button_t key;

bool app_key_init(void *pin_context)
{
    /* config 在 init 时复制，不必一直保留。 */
    const button_config_t config = {
        .debounce_ms = 20,
        .long_press_ms = 1000,
        .double_click_ms = 300,
        .long_press_hold_ms = 100,
    };
    /* 必须先完成平台 GPIO 初始化；此处会立即读取一次。 */
    return button_init(&key, &key_ops, pin_context, &config);
}

void app_key_update(uint32_t elapsed_ms)
{
    button_update(&key, elapsed_ms);

    if (button_take_event(&key, BUTTON_EVENT_CLICK)) {
        /* 处理单击。 */
    }
    if (button_take_event(&key, BUTTON_EVENT_LONG_PRESS_START)) {
        /* 处理长按。 */
    }
    if (button_take_event(&key, BUTTON_EVENT_LONG_PRESS_HOLD)) {
        /* 长按保持期间按指定周期执行，例如持续增加音量。 */
    }
    if (button_take_event(&key, BUTTON_EVENT_REPEAT)) {
        uint32_t count = button_get_repeat_count(&key);
        (void)count; /* 第几次连续按下，第二次开始触发。 */
    }
    if (button_take_event(&key, BUTTON_EVENT_DOUBLE_CLICK)) {
        /* 处理双击。 */
    }
}
```

`config == NULL` 采用默认 20 ms 消抖、1000 ms 长按、300 ms 双击窗口、100 ms HOLD 周期。
`double_click_ms == 0` 关闭双击，恢复短按释放时立即产生 CLICK 的行为。
已有应用若显式配置结构体但未设置新增字段，该字段为 0，仍保持原有行为。
`long_press_hold_ms == 0` 关闭长按保持事件，但保留长按开始事件。
原 `BUTTON_EVENT_LONG_PRESS` 已更名为 `BUTTON_EVENT_LONG_PRESS_START`，应用须同步替换，未保留旧别名。
消抖可设为 0；长按时间必须大于 0。无效初始化返回 false，既不修改对象也不读取硬件。
`context` 允许为 NULL，前提是底层回调支持；操作表和 context 的生命周期须覆盖对象使用期。

## 时间和事件语义

| 事件 | 产生时机 |
| --- | --- |
| `BUTTON_EVENT_PRESS` | 消抖后确认按下 |
| `BUTTON_EVENT_RELEASE` | 消抖后确认释放 |
| `BUTTON_EVENT_CLICK` | 一次短按释放后，等待双击窗口结束；关闭双击时立即产生 |
| `BUTTON_EVENT_DOUBLE_CLICK` | 窗口内第二次短按确认释放时产生，代替这两次单击 |
| `BUTTON_EVENT_LONG_PRESS_START` | 消抖后按下状态达到阈值，每次按住仅一次 |
| `BUTTON_EVENT_LONG_PRESS_HOLD` | 长按开始后，每隔 long_press_hold_ms 产生一次 |
| `BUTTON_EVENT_REPEAT` | 短间隔内再次确认按下，从第二次开始，伴随 PRESS |

长按后释放仍产生 RELEASE，但该次长按不产生 CLICK。
初始化从逻辑释放状态开始，不立即产生事件；如果初始化时已经按住，
随后会在消抖时间满足时报告 PRESS，再开始长按计时。

消抖期间，采样值发生反向变化会重新计时。首次发现新电平时从零开始计时，
不会假设前一次采样到现在之间电平始终不变。零时间更新可以采样，但不会推进时间。
长按计时从确认按下开始，到确认释放为止，包含释放消抖时间；
若长按阈值与确认释放在同一次更新中满足，先产生 LONG_PRESS_START，再产生 RELEASE，不产生 CLICK。

### 单双击边界

双击窗口从第一次短按的确认释放开始，到第二次确认按下为止；
第二次按下必须严格早于窗口结束，恰好达到截止时间时先确认第一次单击。
判断依据是消抖后的边沿，因此窗口需为第二次按下的消抖留出时间。

第二次按下在窗口内确认后，暂停单击超时，等待此次按键结果：
短按释放产生 DOUBLE_CLICK；达到长按阈值则同时确认前一次 CLICK 和当前 LONG_PRESS_START，
随后释放不再产生 CLICK，但确认释放前仍可能产生周期 HOLD。
第二次短按可以在窗口结束后释放，前提是未达到长按阈值。
第二次输入只是抖动、没有确认按下时，原单击窗口继续计时。
三次连续短按按“双击 + 下一次待确认单击”处理。
PRESS 和 RELEASE 始终独立报告，不因单击延迟或双击识别而省略。

### REPEAT 与长按保持

REPEAT 表示反复按下，HOLD 表示持续按住。二者不是同一种连发。

连续按下使用 `double_click_ms` 作为相邻短按释放到下次按下的窗口，
不受“双击完成后开始新单击配对”的影响：三次快速短按的次数依次为 1、2、3，
第二、第三次都报告 REPEAT，而点击分类仍是“双击 + 待确认单击”。
达到窗口截止时间、长按或重新初始化会结束连续序列；`double_click_ms == 0` 同时关闭 REPEAT。
`button_get_repeat_count` 返回最近序列的按下次数，第一次为 1，
计数饱和于 UINT32_MAX；序列结束后保留最近数值，下一序列首次按下重置为 1。
REPEAT 是按下时的即时事件，此时尚不确定该次按下最终会成为短按还是长按。

HOLD 首次到期时间为“确认按下 + long_press_ms + long_press_hold_ms”，
随后按独立周期触发，不随扫描频率改变。实际交付仍受采样周期影响。
更新跨过多个到期点只报告一次，并保留周期余量；应用不得依靠 HOLD 事件次数推算真实时间。
若一次更新同时跨过长按和首次 HOLD 阈值，可以同时取出 START 和 HOLD。
长按及 HOLD 都以消抖后的按住状态为准，因此释放消抖期间仍可能触发，
确认释放后停止；新一轮按下重新开始计时。

例如阈值 1000 ms、HOLD 周期 100 ms：1000 ms 产生 START，1100、1200 ms 等产生 HOLD。
这与 [MultiButton](https://github.com/0x1abin/MultiButton/blob/master/multi_button.c)
长按后每次扫描报告 HOLD 的方式有所区别，目的是避免业务连发速度绑定扫描频率。

`button_take_event` 查询并清除一种事件，重复读取返回 false，其他事件不受影响。
`button_take_events` 一次取出并清除全部事件，返回值使用按位与判断：

```c
uint32_t events = button_take_events(&key);
if (events & BUTTON_EVENT_PRESS) {
    /* 消抖后的按下。 */
}
if (events & BUTTON_EVENT_RELEASE) {
    /* 消抖后的释放。 */
}
```

位标志不保存次数或先后顺序，同类事件多次发生会合并。按需及时消费事件；
需要完整事件队列时由应用调度层取出事件后入队。
`button_is_pressed` 返回消抖后的状态，不额外读取硬件。

## 应用处理事件的两种方式

下面两个示例都在 `button_init()` 成功后使用。示例用短按翻转 LED、长按打开设置。
`post_led_toggle()` 和 `post_open_settings()` 由应用实现，用于向对应任务投递消息。
如果希望短按在释放后立即翻转 LED，可以在初始化时设 `double_click_ms = 0`，
使 `CLICK` 在确认短按释放后立即产生。

### 轮询后用 switch 分发

多个按键由同一个应用集中管理时，可以在每次轮询后取出事件，再用 `switch` 处理。
`button_take_events()` 返回位掩码，同一轮可能有多个事件，因此先逐个检查置位的事件。

```c
#include "button.h"

extern void post_led_toggle(void);
extern void post_open_settings(void);

void button_poll(button_t *key, uint32_t elapsed_ms)
{
    button_update(key, elapsed_ms);
    uint32_t events = button_take_events(key);

    for (uint32_t bit = BUTTON_EVENT_PRESS; bit <= BUTTON_EVENT_LONG_PRESS_HOLD;
         bit <<= 1)
    {
        if ((events & bit) == 0)
            continue;

        switch ((button_event_t)bit)
        {
        case BUTTON_EVENT_CLICK:
            post_led_toggle();
            break;
        case BUTTON_EVENT_LONG_PRESS_START:
            post_open_settings();
            break;
        default:
            break;
        }
    }
}
```

### 用 button_attach 注册回调

初始化后，可以用 `button_attach(button, event, callback, context)` 为单个事件注册回调。
事件必须是一个 `BUTTON_EVENT_*` 值。回调收到按键对象、事件和注册时传入的上下文。
同一按键的同一事件再次注册时会替换原处理函数，传入 `NULL` 回调可取消注册。
重新初始化按键会清空注册。

各模块可以为同一个按键注册自己关心的事件。下面的例子把同一个已初始化的
`button_t *` 交给 LED 模块和设置模块，分别绑定短按和长按。

```c
#include "button.h"

extern void post_led_toggle(void);
extern void post_open_settings(void);

/* LED 模块 */
static void on_led_click(button_t *button, button_event_t event, void *context)
{
    (void)button;
    (void)event;
    (void)context;
    post_led_toggle();
}

bool led_bind_key(button_t *key)
{
    return button_attach(key, BUTTON_EVENT_CLICK, on_led_click, NULL);
}

/* 设置模块 */
static void on_settings_hold(button_t *button, button_event_t event, void *context)
{
    (void)button;
    (void)event;
    (void)context;
    post_open_settings();
}

bool settings_bind_key(button_t *key)
{
    return button_attach(key, BUTTON_EVENT_LONG_PRESS_START, on_settings_hold, NULL);
}

void settings_unbind_key(button_t *key)
{
    (void)button_attach(key, BUTTON_EVENT_LONG_PRESS_START, NULL, NULL);
}
```

按键初始化后，应用启动代码用同一个 `key` 调用 `led_bind_key(key)` 和
`settings_bind_key(key)`，检查返回值，再周期调用 `button_update(key, elapsed_ms)`。

`button_update()` 完成状态更新后，会在调用它的线程内同步执行本轮新事件的回调。
同一轮有多个事件时，按事件位从低到高分发。回调分发后，事件仍可由
`button_take_event()` 或 `button_take_events()` 读取。处理同一业务动作时选择一种入口，
避免重复执行。回调应快速返回，也可以向其他任务的队列投递消息。

## 调度与并发

建议每 5 ms 更新一次，各对象分别调用，传入实际经过的时间：

```c
/* board_millis() 由应用提供 uint32_t 毫秒计数。
 * 在所有按键初始化完成后建立基准。 */
uint32_t previous = board_millis();
for (;;) {
    uint32_t now = board_millis();
    uint32_t elapsed_ms = now - previous;
    previous = now;
    button_update(&key1, elapsed_ms);
    button_update(&key2, elapsed_ms);
    /* 及时消费事件，再执行其他非阻塞任务。 */
}
```

RTOS 下可由一个任务周期更新并取事件，其他任务通过消息队列接收应用消息。
若多个任务直接访问同一个对象，须用同一把锁保护更新、读取状态和取事件。
不要在中断中与任务同时修改同一对象；回调也不要重入同一对象。

即使 elapsed_ms 很大，每次 update 也只读取一次引脚，不会模拟多次采样。
主循环阻塞会漏掉短按，不能靠补传时间修复。计时器使用饱和加法避免溢出，
但输入采样丢失问题仍须由调用方保证调度频率来解决。
所有操作必须在初始化成功后执行；断言复用 [eKit ports](../../ports/assert_readme.md)。

## 构建和测试

将 `eKit/devices/src/button.c` 加入工程，头文件路径包含
`eKit/devices/include` 和 `eKit/ports`。没有额外源文件或 RTOS 链接依赖。

在仓库根目录执行：

```sh
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I eKit/devices/include -I eKit/ports eKit/devices/src/button.c eKit/test/test_button.c -o eKit/test/test_button.exe
./eKit/test/test_button.exe
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I eKit/devices/include -I eKit/ports eKit/devices/src/button.c eKit/test/test_button_double.c -o eKit/test/test_button_double.exe
./eKit/test/test_button_double.exe
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I eKit/devices/include -I eKit/ports eKit/devices/src/button.c eKit/test/test_button_hold_repeat.c -o eKit/test/test_button_hold_repeat.exe
./eKit/test/test_button_hold_repeat.exe
```

主机测试覆盖按下/释放抖动、短按、长按阈值、长按释放、启动时按住、
多实例、事件消费与合并、零消抖、参数错误和计数饱和。
双击测试另覆盖单击延迟、双击互斥、截止时间、第二次按下抖动、短按后长按和三连击。
HOLD/REPEAT 测试覆盖长按开始与连发边界、迟到合并、释放停止、三次连续按下计数、
序列超时重置、多实例、大时间值以及功能关闭。
尚未在目标板上验证 GPIO 适配和实际采样精度。
