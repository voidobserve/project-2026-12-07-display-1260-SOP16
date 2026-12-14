# 深井电导率显示板（TX8C1260 SOP16）

显示板固件（v0.3）：**上电默认关机**（MCU 进入 SLEEP）→ 长按 K1 2 s 开机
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

- 芯片：TX8C1260SO16，48 MHz，Keil C51；CLI 只做编译校验（`OPTIMIZE (8,SPEED)`），**hex 一律在 μVision 里 Rebuild 生成**。当前源码是完整产品流程（`system_bring_up()` 里 tick/key/master/battery 全在初始化），调试打印开着（`USER_DEBUG_LOG_ENABLE=1`）；2026-12-11 这一版**未跑 CLI 构建**。
- 485：UART1，P12=TX、P13=RX、P11=DE，9600 8N1；探头地址 0x02；一次读 6 个寄存器（17 字节应答）。
- 调试打印：UART0，TX=P27（只发不收）；`USER_DEBUG_LOG_ENABLE=1` 时占用 P27，绿灯功能自动屏蔽。
- 电源：P03 同时给"探头 9V + 485/AIP650 3.3V_SW"，高有效；关机 P03=0。
- 显示自检：`DISPLAY_SELFTEST=1` 时只跑显示图案（全亮/逐位/逐段/1234/25.3），用于板级排查"屏不亮"；自检不响蜂鸣器，长按 K1 2 s 可退出。
- 显示：AIP650 两线（**P15=DIN、P14=CLK**），4 位共阴，1=亮；切页/切单位先显示 C/F/EC 1 s；
  开机等 100 ms 让 AIP650 完成上电复位，每 2 s 重发使能并整屏重写（丢首帧/干扰可自恢复）；
  CLK 半周期约 5.5 µs（≈91 kHz，`DISPLAY_DELAY_LOOPS=20`），低于手册建议的 100 kHz。
- 按键：K1=P02（长按 2 s 开关机、短按切页）、K2=P30（温度页切 ℃/℉）；消抖约 40 ms，长按 2.03 s 触发。
- 灯：P27 绿灯（开机常亮；`USER_DEBUG_LOG_ENABLE=1` 时改作调试串口 TX，绿灯自动屏蔽）、P21 红灯（电池 <6.0 V，6.3 V 恢复）。
- 蜂鸣器：P16，有源低电平响（`BUZZER_PASSIVE=1` 可切无源 2.7 kHz 方波）；入水 0→1 响两声。
- 电池：P00 ADC，**1M/220K 分压（≈5.55:1）**，开机 2 s 后采，8 次平均；ADC 用**内部 2.4 V 基准**（不跟电池、
  3.3 V 稳压走）、时钟 3 MHz（手册上限 9.6 MHz，取最慢）、采样 32 个时钟。
- 低功耗：关机进 SLEEP（芯片 3.4 µA @3.3 V），P02 低电平唤醒；**睡前关看门狗**（WDT 在 SLEEP 中到点会复位整个系统），唤醒后重开 1 s；板上 9V 分压常通约 7 µA（1M/220K），实测整机待机在几十 µA 以内。
- 调试打印：打印统一写 `LOG(...)`（开关为 1 时等于 `printf`；为 0 时**整个 `bsp_uart0` 不编译、`LOG` 干脆不定义**，所有调用点都用 `#if USER_DEBUG_LOG_ENABLE` 包住）；`USER_DEBUG_LOG_ENABLE=1` 时走**独立的调试口 UART0 / P27**（只发不收），
  与 485 完全分开——不再是"和 Modbus 共用总线"，也就不需要按行缓冲 / 让路 / 清回显；
  正式出货设 0（此时 P27 恢复成绿灯）。两个口各自的字节出口：打印 `bsp_uart0_send_byte()`、485 `bsp_uart1_send_byte()`。
- 绿灯：`USER_DEBUG_LOG_ENABLE=1` 时 P27 被调试串口占用，**绿灯功能自动屏蔽**（`bsp_pin` 里处理）；
  红灯 P21 不受影响。
- 串口自检：`DEBUG_UART_TX_TEST=1` 上电即死循环 `LOG("uart0 P27 test\n")`，用来验证 P27/接线；
  不焊 485 芯片时用 USB-TTL 直连 P12/P13（485）+ P27（打印）+ WebUI 模式 A/C，
  见 `docs/02-排查与已知坑.md` 的"不焊 485 芯片时的台架测法"。
- **P12/P27 复用坑**：`FOUT_S12=uart1_tx`、`FOUT_S27=uart0_tx`，引脚模式都设 0x1；
  初始化后若有代码再改 `P1_MD0`/`P2_MD0`，发送前必须重设，否则分析仪上只有 GPIO 波形、没有 UART。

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
两页显示（温度 ℃/℉、电导率）、C/F/EC 1 s 标识、离线 `NC`、无效/超量程 `----`、
有水每 3 s 滴滴两声（没水立即停）、双色灯（**低电量时绿灯灭、只亮红灯**）、电池低电检测、显示 2 s 自愈刷新。

已修复（审核发现）：液位取错字节导致入水不响、SLEEP 期间看门狗复位、AIP650 首帧可能丢、
上电前显示/蜂鸣器脚反灌、ACK 对拉、显示时钟过快、调试形态"先松手才认键"可能卡死。

未做/待确认：蜂鸣器实测类型（有源/无源）、关机实测电流与唤醒稳定性、
探头命令（0x0020，暂不用）、AIP650 硬件加固、上板验证、软件码【`XXXX`】。
详见 `docs/02-排查与已知坑.md`。

## 当前状态（2026-12-14）

**已实现并上板验证过**：上电默认关机（SLEEP）、长按 2 s 开关机、两页显示（温度/电导率）、
C/F/EC 标识、NC/----、切页切单位、蜂鸣（开机/关机/有水重复提示）、AIP650 四点段码位序修正、8 级亮度、
显示帧临界区、调试打印、WebUI 工具「Modbus 帧 / 打印数据」分流。

**2026-12-11 收尾**：串口拆成两个独立口——485 走 UART1（`bsp_uart1`，P12/P13/P11），调试打印走 UART0（`bsp_uart0`，P27），`set_busy()` 让路机制整删；
`main.c` 的 tick/key/master/battery 初始化已恢复，打印直接发、不再缓冲也不用让路，
台架（USB-TTL 直连）与整机（焊 485）共用同一份代码。这一版**未编译、未上板**。

**下一步待办**：

1. 焊回 485 芯片，接探头做整机联调（CLI 先跑一遍构建确认 0 error / 0 warning）；
2. 正常模式显示验证（现在 UART 通了，可用 `[SEG]` 打印核对页/单位/段码）；
3. 待实测项：睡眠电流（目标 <100 µA，板子自身约 60 µA；分压已改 1M/220K，常通约 7 µA）、蜂鸣器类型（有源/无源）、水位重复提示、低电时绿灯灭只亮红灯、ADC 精度（1M/220K 高阻源需校准）、300 m 链路；
4. 调试完成后 `USER_DEBUG_LOG_ENABLE=0` 出正式版。
