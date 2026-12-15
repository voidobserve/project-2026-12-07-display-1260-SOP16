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

- 芯片：TX8C1260SO16，48 MHz，Keil C51；CLI 只做编译校验（`OPTIMIZE (8,SPEED)`），**hex 一律在 μVision 里 Rebuild 生成**。当前源码是完整产品流程（`system_bring_up()` 里 tick/key/master/battery 全在初始化），**生产版 `USER_DEBUG_LOG_ENABLE=0`**；2026-12-15 的工作树修复（P12 路由、K1 睡眠门、UART0 唤醒重路由、ACK 槽上拉等）已于 11:13 用 μVision 编译通过（`code=8616`，0 error / 0 warning），软件码 【`DC49`】，上板待验证。
- 485：UART1，P12=TX、P13=RX、P11=DE，9600 8N1；探头地址 0x02；一次读 6 个寄存器（17 字节应答）。
- 调试打印：UART0，TX=P27（只发不收）；`USER_DEBUG_LOG_ENABLE=1` 时占用 P27，绿灯功能自动屏蔽；当前生产版为 0，P27 是绿灯。
- 电源：P03 同时给"探头 9V + 485/AIP650 3.3V_SW"，高有效；关机 P03=0。
- 显示自检：`DISPLAY_SELFTEST=1` 时只跑显示图案（全亮/逐位/逐段/1234/25.3），用于板级排查"屏不亮"；自检不响蜂鸣器，长按 K1 2 s 可退出。
- 显示：AIP650 两线（**P15=DIN、P14=CLK**），4 位共阴，1=亮；切页/切单位先显示 C/F/EC 1 s；
  开机等 100 ms 让 AIP650 完成上电复位，每 2 s 重发使能并整屏重写（丢首帧/干扰可自恢复）；
  CLK 半周期约 5.5 µs（≈91 kHz，`DISPLAY_DELAY_LOOPS=20`），低于手册建议的 100 kHz。
- 按键：K1=P02（长按 2 s 开关机、短按切页）、K2=P30（温度页切 ℃/℉）；消抖约 40 ms，长按 2.03 s 触发。
- 灯：P27 绿灯（开机常亮；`USER_DEBUG_LOG_ENABLE=1` 时改作调试串口 TX，绿灯自动屏蔽）、P21 红灯（电池 <6.0 V，6.3 V 恢复）。
- 蜂鸣器：P16，有源低电平响（`BUZZER_PASSIVE=1` 可切无源 2.7 kHz 方波）；入水响两声，之后有水期间每 3 s 再响两声（没水立即停）。
- 电池：P00 ADC，**1M/220K 分压（≈5.55:1）**，开机 2 s 后采，8 次平均；ADC 用**内部 2.4 V 基准**（不跟电池、
  3.3 V 稳压走）、时钟 3 MHz（手册上限 9.6 MHz，取最慢）、采样 256 个时钟（约 85 µs）。
- 低功耗：关机进 SLEEP（芯片 3.4 µA @3.3 V），P02 低电平唤醒；**睡前关看门狗**（WDT 在 SLEEP 中到点会复位整个系统），唤醒后重开 1 s；板上 9V 分压常通约 7 µA（1M/220K），实测整机待机在几十 µA 以内。
- 调试打印：所有打印调用点都包在 `#if USER_DEBUG_LOG_ENABLE` 内；多数写 `LOG(...)`（即 `printf`），少量直接 `printf`
  （`uart0 init`、`bsp_sleep_enter before`、`R1`~`R4`、`LONG`、`[DSP]`、`[Sleep]`），两者等价。为 0 时**整个 `bsp_uart0` 不编译、`LOG` 不定义**；
  `USER_DEBUG_LOG_ENABLE=1` 时走**独立的调试口 UART0 / P27**（只发不收），与 485 完全分开——不再需要按行缓冲 / 让路（485 侧仍保留 `flush_rx` 清回显）；
  `[RAW]`/`[FRM]` 等诊断只在调试版编译。当前生产版为 0（P27 恢复绿灯）。两个口各自的字节出口：打印 `bsp_uart0_send_byte()`、485 `bsp_uart1_send_byte()`。
- 绿灯：`USER_DEBUG_LOG_ENABLE=1` 时 P27 被调试串口占用，**绿灯功能自动屏蔽**（`bsp_pin` 里处理）；
  红灯 P21 不受影响。
- 串口自检：`DEBUG_UART_TX_TEST=1`（需同时 `USER_DEBUG_LOG_ENABLE=1`）上电即死循环 `LOG("uart0 P27 test\n")`，用来验证 P27/接线；
  不焊 485 芯片时用 USB-TTL 直连 P12/P13（485）+ P27（打印）+ WebUI 模式 A/C，
  接法写在 `docs/02-排查与已知坑.md`。
- **P12/P27 复用坑**：`FOUT_S12=uart1_tx`、`FOUT_S27=uart0_tx`，引脚模式都设 0x1；
  **P12 只在 P03=1 + 100 ms 后由 `bsp_uart1_tx_enable()` 路由一次**（上电/唤醒/睡前保持 GPIO 输出低，防倒灌 3.3V_SW）；
  `bsp_uart1_send()` 不再每次重设。初始化后若有代码再改 `P1_MD0`/`P2_MD0`，必须在 P03=1 后重新调 `bsp_uart1_tx_enable()`，
  否则分析仪上只有 GPIO 波形、没有 UART。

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
上电前显示/蜂鸣器脚反灌、ACK 对拉、显示时钟过快、调试形态"先松手才认键"可能卡死、
睡眠门混入 K2 导致卡键不睡（2026-12-15，坑 57）。

未做/待确认：蜂鸣器实测类型（有源/无源）、关机实测电流与唤醒稳定性、
探头命令（0x0020，暂不用）、AIP650 硬件加固、上板验证、2026-12-15 工作树修复的上板验证、软件码【`XXXX`】。
细节在 `docs/02-排查与已知坑.md`。

## 当前状态（2026-12-15）

**已实现并上板验证过**：上电默认关机（SLEEP）、长按 2 s 开关机、两页显示（温度/电导率）、
C/F/EC 标识、NC/----、切页切单位、蜂鸣（开机/关机/有水重复提示）、AIP650 四点段码位序修正、8 级亮度、
显示帧临界区、调试打印、WebUI 工具「Modbus 帧 / 打印数据」分流。

**2026-12-11 收尾（历史）**：串口拆成两个独立口——485 走 UART1（`bsp_uart1`，P12/P13/P11），调试打印走 UART0（`bsp_uart0`，P27），`set_busy()` 让路机制整删；
`main.c` 的 tick/key/master/battery 初始化已恢复，打印直接发、不再缓冲也不用让路，
台架（USB-TTL 直连）与整机（焊 485）共用同一份代码。这一版**未编译、未上板**。

**2026-12-15（b02cad6）**：485 唤醒无波形根因修复（UART1 模块时钟第一句先开）；清接收缓冲移到末字节发完、DE 未放开时；
receiver 帧头重同步；打印统一 `%u`/`(uint16)` 并补 `[RAW]` 原始帧；生产版 `USER_DEBUG_LOG_ENABLE=0`；坑 51~55。

**2026-12-15 工作树修复（已提交并打 tag `DC49`；11:13 已用 μVision 编译 `code=8616`，0 error/0 warning；上板待验证）**：P12 只在 P03=1 + 100 ms 后由 `bsp_uart1_tx_enable()` 路由，
上电/唤醒/睡前保持 GPIO 输出低；UART0/UART1 模块时钟第一句先开；唤醒在 `system_init()` 后重开 UART0（`system_init` 会清 FOUT_S27）；
睡眠门只认 K1；receiver 溢出先于帧头检查；`sleep_wake_config()` 不再读写 `LP_CON`；ACK 槽临时开 P15 上拉；
文档同步到当前代码（含循环写法统一为 `while (1)` 等修正）；坑 56~58。交付件 `code/2026-12-15-1260-SOP16-CRC-DC49-显示板.hex`，软件码 【`DC49`】。

**下一步待办**：

1. 上板验证 DC49（已含 ACK 槽上拉）：唤醒日志 `[W]`→`R2`→`R3`→`R4`→`LONG`、485 波形/`[RAW]len=17`、睡眠时 P12 电平与整机电流、K2 卡键不挡关机；
2. 焊回 485 芯片，接探头做整机联调（CLI 先跑一遍构建确认 0 error / 0 warning）；
3. 正常模式显示验证（可用 `[SEG]` 打印核对页/单位/段码）；
4. 待实测项：睡眠电流（目标 <100 µA，板子自身约 60 µA；分压已改 1M/220K，常通约 7 µA）、蜂鸣器类型（有源/无源）、水位重复提示、低电时绿灯灭只亮红灯、ADC 精度（1M/220K 高阻源需校准）、300 m 链路、反复唤醒 100 次；
5. 台架要看 `[RAW]`/`[FRM]` 时临时把 `USER_DEBUG_LOG_ENABLE` 改 1（此时 P27 归调试口、绿灯屏蔽）；正式出货保持 0。
