# STM32 称重反馈定量灌装机

用 HX711 测量杯中清水的净重，STM32 根据距目标还差多少克控制蠕动泵。旋钮每格调节 1 g，设定范围 50～300 g。控制程序使用 STM32F103C8T6、HAL 库和裸机状态机。

[整机固件](Fianl/)已集成自动去皮、快慢两档给液、提前停泵、稳定复测、限次补液和故障停机。16 个工程均通过 ARMCC 5 编译与链接。

首次接线时请断开泵的 12 V 电源，先用 [FillingMachine07](FillingMachine07/) 核对两路输出，再按[项目说明书](项目说明书.md)操作。

[项目说明书](项目说明书.md) · [调试记录](调试记录.md) · [编译检查](编译检查.md) · [最终工程](Fianl/) · [串口数据整理](统计灌装.py)

## 选择工程

每个目录都有独立的 `FillingMachine.ioc`、驱动库和 Keil 工程。下载仓库并解压后，打开对应目录里的 `MDK-ARM/FillingMachine.uvprojx`。不需要先用 CubeMX 重新生成。

| 目录 | 用途 |
| --- | --- |
| [FillingMachine01](FillingMachine01/) · [02](FillingMachine02/) · [03](FillingMachine03/) | 板载灯、串口收发、OLED 地址扫描与显示 |
| [FillingMachine04](FillingMachine04/) · [05](FillingMachine05/) | 原始计数、两点标定、滤波和判稳 |
| [FillingMachine06](FillingMachine06/) | 旋钮、三键、去皮和提示音联调，无泵输出 |
| [FillingMachine07](FillingMachine07/) | 只查两路 PWM，禁止接泵。原版命令可维持输出 5 秒 |
| [FillingMachine07_Jog](FillingMachine07_Jog/) | 限时点动，核对方向、起动占空比和停泵 |
| [FillingMachine08](FillingMachine08/) | 手动去皮，单速到重停泵，允许 20 g 小目标 |
| [FillingMachine09](FillingMachine09/) | 自动去皮、快慢切换和按增重速度提前停泵 |
| [FillingMachine10](FillingMachine10/) | 稳定复测、限次补液、有限幅的余量修正 |
| [FillingMachine11](FillingMachine11/) | 增加未滤波超重保护，集中验证异常停机 |
| [FillingMachine12](FillingMachine12/) | 可选回抽、双页参数保存和独立看门狗 |
| [FillingMachine13](FillingMachine13/) | 逐轮记录杯重、占空比和回抽设定，供重复性试验使用 |
| [FillingMachine14](FillingMachine14/) · [Fianl](Fianl/) | 集成版，增加启动提示和显示器自检提示，两份源码相同 |

第 07 步点动版起共用分阶段控制代码，实际开放的功能由各目录的 `Core/Inc/stage.h` 决定。早期阶段同样保留停止、失联和超时保护。01～07 来自历史工程，后续目录按实验路线新建。

## 灌装数据怎么查看

单片机通过串口输出每轮的目标重量、净重、误差、耗时、补液次数和停止原因。电脑端的 [统计灌装.py](统计灌装.py) 读取保存的日志，生成过程表、逐次记录、汇总表和重量曲线。单片机独立运行时无需安装 Python。

## 主要代码

- [控制流程](Fianl/Core/Src/app_fill.c)处理启动条件、净重、阶段切换和停机原因。
- [称重滤波](Fianl/Core/Src/app_weight_filter.c)按新样本间隔更新重量，用稳定窗口判断是否可以去皮或结算。
- [泵输出](Fianl/Core/Src/bsp_pump.c)负责双路互斥、换向间隔和停止锁定。
- [参数保存](Fianl/Core/Src/app_param.c)校验标定系数，交替写入两页片内存储器。

仅用于有人值守的清水原型试验。软件停止键不能代替切断泵电源的独立措施。厂商驱动、启动文件及 CubeMX 生成区保留原有许可和工具标记。
