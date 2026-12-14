# eLab EDF GPIO DTS 生成器

这是一个只支持 GPIO 的小型 DTS 前端，不依赖 Zephyr `dtc`。它解析板级 DTS、按照
JSON binding 校验属性和 phandle，然后生成供现有 EDF/STM32 驱动展开的 X-Macro 头文件。

## 目录职责

- `tools/elab_gpio_dtgen.py`：词法分析、语法树、binding 校验、引用解析和代码生成。
- `bindings/`：目前支持的 controller 与 GPIO spec 属性规则。
- 板级 `dts/*.dts`：具体芯片端口及引脚连接。
- 板级 `dts/generated/board_gpio_dt.h`：生成结果，不应手工编辑。

## 生成命令

在仓库根目录运行：

```powershell
python "3. stm32f103vct6_servor_contrl/elab/edf/dts/tools/elab_gpio_dtgen.py" `
  "3. stm32f103vct6_servor_contrl/project/stm32f103vct6/dts/stm32f103vct6.dts" `
  -o "3. stm32f103vct6_servor_contrl/project/stm32f103vct6/dts/generated/board_gpio_dt.h"
```

CI 或编译前检查生成文件是否最新：

```powershell
python "3. stm32f103vct6_servor_contrl/elab/edf/dts/tools/elab_gpio_dtgen.py" `
  "3. stm32f103vct6_servor_contrl/project/stm32f103vct6/dts/stm32f103vct6.dts" `
  -o "3. stm32f103vct6_servor_contrl/project/stm32f103vct6/dts/generated/board_gpio_dt.h" `
  --check
```

`project/stm32f103vct6/dts/generate_gpio_dts.bat` 封装了相同命令，并已经配置为
`template.uvprojx` 的 Before Build 步骤。Keil 每次构建前都会刷新生成头文件；Python 或
生成器返回失败时停止构建。

## 当前边界

controller 节点只支持 STM32F103VC 的 GPIOA 到 GPIOE。GPIO spec 保存 controller、pin、
有效电平、驱动类型、上下拉和速度；方向和初始电平由 LED、按键等 GPIO consumer 在注册时
决定。生成器会拒绝错误地址、越界 pin、重复物理 pin、未知属性和失效 phandle。
