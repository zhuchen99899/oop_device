# eKit

| 目录 | 职责 |
| --- | --- |
| [devices](devices) | LED、Light、Button 等通用设备行为 |
| [drivers](drivers) | 具体芯片的寄存器和通信协议 |
| [algorithms](algorithms) | SOC 估算、PID 等算法 |
| `components/` | 预留给状态机、链表等通用构件 |
| [ports](ports) | eLab、Zephyr 等平台的适配 |
| [test](test) | eKit 的主机单元测试 |

当前设备的使用说明见 [LED](devices/doc/led_readme.md)、[Light](devices/doc/light_readme.md)
和 [Button](devices/doc/button_readme.md)。板级应用的集成测试放在各自的项目中。
