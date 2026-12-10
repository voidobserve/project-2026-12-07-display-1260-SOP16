# 深井电导率显示板（TX8C1260 SOP16）

显示板固件（v0.2）：**上电默认关机**（MCU 进入 SLEEP）→ 长按 K1 2 s 开机
→ P03 给探头 9V / 485 / 数码管供电 → 每 1 s 经 485 读探头（Modbus 从站 0x02）
`0x0002~0x0007`（状态/故障/温度/电导率/TDS/液位）→ 4 位数码管两页显示
（温度、电导率）+ 按键 + 双色指示灯 + 入水"滴滴" + 长按关机后进低功耗。

## 快速开始

| 事项 | 命令 / 位置 |
| --- | --- |
| 构建 | `pwsh -File .agents/tools/build.ps1`（0 error / 0 warning） |
| 自检产物 | `.agents/build/Demo.hex`、`.agents/build/listings/*.lst`（编译选项与 μVision 一致：`OPTIMIZE (8,SPEED)`） |
| 烧录产物 | μVision 打开 `Project/Keil/Project.uvproj` → Rebuild → 烧 `Project/Keil/Release/Objects/project.hex`（烧前必须重编译） |
| 引脚/功能 | `脚位和功能.md` |
| 文档 | `docs/README.md` |

## 关键事实

- 芯片：TX8C1260SO16，48 MHz，Keil C51；`code=8766 xdata=237 data=9.0`（2026-12-10 调试打印走 485 后重建，SPEED 优化）；调试版（`USER_DEBUG_LOG_ENABLE=1`）`code=10163`。
- 485：UART0，P12=TX、P13=RX、P11=DE，9600 8N1；探头地址 0x02；一次读 6 个寄存器（17 字节应答）。
- 电源：P03 同时给"探头 9V + 485/AIP650 3.3V_SW"，高有效；关机 P03=0。
- 显示自检：`DISPLAY_SELFTEST=1` 时只跑显示图案并用蜂鸣器报 AIP650 ACK（1 声=有应答，3 声=无应答），用于板级排查"屏不亮"。
- 显示：AIP650 两线（**P15=DIN、P14=CLK**），4 位共阴，1=亮；切页/切单位先显示 C/F/EC 1 s；
  开机等 100 ms 让 AIP650 完成上电复位，每 2 s 重发使能并整屏重写（丢首帧/干扰可自恢复）；
  CLK 半周期约 2.5 µs（≈200 kHz），远低于器件上限。
- 按键：K1=P02（长按 2 s 开关机、短按切页）、K2=P30（温度页切 ℃/℉）；消抖约 40 ms，长按 2.03 s 触发。
- 灯：P27 绿灯（开机常亮）、P21 红灯（电池 <6.0 V，6.3 V 恢复）。
- 蜂鸣器：P16，有源低电平响（`BUZZER_PASSIVE=1` 可切无源 2.7 kHz 方波）；入水 0→1 响两声。
- 电池：P00 ADC，100K/20K 分压，开机 2 s 后采，8 次平均；ADC 时钟 6 MHz、采样 32 个时钟（适配 16.7 kΩ 源阻抗）。
- 低功耗：关机进 SLEEP（芯片 3.4 µA @3.3 V），P02 低电平唤醒；**睡前关看门狗**（WDT 在 SLEEP 中到点会复位整个系统），唤醒后重开 1 s；板上 9V 分压常通约 75 µA，整机约 80 µA。
- 调试：`USER_DEBUG_LOG_ENABLE=1` 时 printf 走 485（与 Modbus 共用 P12）：按行缓冲、整行发，
  发前等 Modbus 事务结束，发完清回显；WebUI 工具会把打印行和 Modbus 帧分成两个视图。

## 目录

```
User/            业务代码（main.c、user_config.h、component/{bsp,common,receiver,transmitter,app}）
Libraries/       原厂 SDK（不改）
Project/Keil/    Keil 工程（Project.uvproj）
docs/            工程文档
.agents/         本地配置与构建脚本（不入库）
```

## 已实现 / 未做

已实现：上电默认关机 + SLEEP 低功耗（睡前关狗）、长按开关机、探头 1 s 轮询（状态与数据同帧）、
两页显示（温度 ℃/℉、电导率）、C/F/EC 1 s 标识、离线 `nC`、无效/超量程 `----`、
入水滴滴、双色灯、电池低电检测、显示 2 s 自愈刷新。

已修复（审核发现）：液位取错字节导致入水不响、SLEEP 期间看门狗复位、AIP650 首帧可能丢、
上电前显示/蜂鸣器脚反灌、ACK 对拉、显示时钟过快、调试形态"先松手才认键"可能卡死。

未做/待确认：蜂鸣器实测类型（有源/无源）、关机实测电流与唤醒稳定性、
探头命令（0x0020，暂不用）、AIP650 硬件加固、上板验证、软件码【`XXXX`】。
详见 `docs/05-排查与已知坑.md`。
