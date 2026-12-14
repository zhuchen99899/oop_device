# eKit 断言适配

公共入口为 `ekit_assert.h` 中的 `EKIT_ASSERT(condition)`。这是宏，保留断言展开位置
和表达式；不通过函数指针间接调用。断言用于尽早发现程序使用错误，不是异常恢复机制，
也不提供线程同步。关闭检查后，非法对象仍可能导致崩溃。

## 选择后端

在目标工程的根 Kconfig 中引入（路径相对工程根目录）：

```kconfig
source "eKit/Kconfig"
```

`eKit/Kconfig` 使用 `rsource` 引入 `ports/Kconfig`；需要支持相对 source 的
Kconfig 工具。菜单中的 choice 保证只选择一种后端：

| 配置符号 | 实现 | 启用条件 |
| --- | --- | --- |
| `CONFIG_EKIT_ASSERT_STD` | 标准 C `assert`，默认 | 不定义 `NDEBUG` |
| `CONFIG_EKIT_ASSERT_ZEPHYR` | Zephyr `__ASSERT` | 平台自身启用断言 |
| `CONFIG_EKIT_ASSERT_RTT` | RT-Thread `RT_ASSERT` | 平台启用 `RT_DEBUGING_ASSERT` |
| `CONFIG_EKIT_ASSERT_ELAB` | 当前仓库 eLab `_assert` | 链接其原生断言处理实现 |
| `CONFIG_EKIT_ASSERT_NONE` | 不检查、不求值 | 显式关闭 eKit 断言 |

没有配置时使用标准 C 后端。手动定义多个有效后端会触发编译错误。
配置为 0 的符号不参与选择。`condition` 中不要放必须执行的赋值、初始化等副作用。
各原生后端的关闭语义由平台决定，不能依赖条件表达式一定执行。

## 配置进入编译过程

Kconfig 只描述菜单，必须通过目标工程的配置工具生成头文件，并让**所有**包含 LED
头文件的编译单元使用一致配置。此改动没有替目标工程自动运行 menuconfig 或修改 BSP 构建。

- **Zephyr**：引入 Kconfig 后在 `prj.conf` 设置 `CONFIG_EKIT_ASSERT_ZEPHYR=y`。
  Zephyr 构建生成配置；`__ZEPHYR__` 环境下适配头包含
  `<zephyr/generated/autoconf.h>`。同时启用当前 SDK 的原生断言选项；
  常见版本使用 `CONFIG_ASSERT=y`，新版本可通过 DEFAULT assertion module 的等级配置。
  使用 `__ASSERT` 兼容入口，保留较老 SDK 的可用性。
- **RT-Thread**：menuconfig 选择 RTT 后端，生成的 `rtconfig.h` 通常使用
  `EKIT_ASSERT_RTT`，不带 `CONFIG_`；适配头同时兼容这两种命名。
  必须在包含 `ekit_assert.h` 前包含 `rtconfig.h`，例如为所有编译单元配置
  `-include rtconfig.h`。也可将编译宏 `EKIT_CONFIG_HEADER` 定义为带双引号的
  字符串 `"rtconfig.h"`，让适配头自行包含。启用 BSP 中的原生断言设置。
- **eLab**：由上层 Kconfig 工具输出配置头后，通过 `-include` 或
  `EKIT_CONFIG_HEADER` 引入，选择 `CONFIG_EKIT_ASSERT_ELAB=1`。
  当前仓库没有现成的 eLab Kconfig 构建流水线；也可直接通过编译宏选择后端。
  头文件路径需包含仓库根目录及实际 `elab_config.h` 所在目录，链接原有断言实现。
- **裸机/主机**：无需配置工具即可使用标准 assert；可用编译宏选择其他后端。

所有工程都将 `eKit/ports` 加入头文件搜索路径。LED 工程还需添加
`eKit/devices/include`，并编译 `eKit/devices/src/led.c`。
这是新增的编译依赖，包含 LED 公共头文件的应用文件也需要这些搜索路径。

## eLab 适配细节

本仓库的 `elab_assert(condition)` 使用文件级 `TAG`，并且其头文件会重新定义标准
`assert`。eKit 不要求应用为了公共内联函数额外声明 TAG，直接使用相同的原生
`_assert(expression, 0, __FILE__, __LINE__)` 处理函数。
原生头文件重定义标准 assert 的行为仍存在；eKit 自己的调用始终使用 `EKIT_ASSERT`。

## LED 检查范围

LED 操作检查对象非空、操作表非空、底层设置回调非空。
`led_update` 还检查模式范围和闪烁周期，提前定位无效状态。
公共内联函数的检查位置通常落在 `led.h` 的内部检查函数，
调用者可通过调试器调用栈进一步定位。

`led_init` 参数无效仍返回 false，`led_blink` 的零时长仍返回 false；
这些属于已有可恢复错误接口，不改为强制终止。
所有其他操作须在成功初始化后调用。断言不能可靠识别任意未初始化内存或悬空指针。

## 验证范围

主机功能测试覆盖标准后端和关闭后端；原生后端分派、失败路径、表达式位置及
if/else 宏安全性由 `eKit/test/test_assert.c` 检查。
RT-Thread、Zephyr 使用 `assert_support` 下的接口替身；eLab 使用仓库真实头文件，
只替换最终终止处理函数。替身目录只能用于测试，不能添加到目标固件搜索路径。
未在三个平台的目标工具链上编译、上板验证，未运行其 menuconfig。

接口依据：[Zephyr 断言头文件](https://github.com/zephyrproject-rtos/zephyr/blob/main/include/zephyr/sys/__assert.h)、
[RT-Thread 断言宏](https://github.com/RT-Thread/rt-thread/blob/master/include/rtthread.h)、
[本仓库 eLab 断言头文件](../../elab/common/elab_assert.h)。
