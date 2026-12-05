# GD32F470 混合信号分离装置

ADC 采集混合信号 → FFT 分析 → 双路片上 DAC 同步输出 A'、B'（0°~180° 步进 5° 可调），串口实时驱动 **TJC8048X270_011R（800×480）** 绘制界面。

## 构建

```powershell
E:\Tools\XMake\xmake.exe            # 输出干净的 build/GD32_FFTFilter.elf（自动清理临时对象文件）
E:\Tools\XMake\xmake.exe f -m debug # 切换 Debug 模式
```

## 引脚分配

| 功能 | 引脚 | 外设 |
|---|---|---|
| 混合输入 | PC0 | `ADC0_IN10`（0~3.3V，需直流偏置）|
| A' / B' 输出 | PA4 / PA5 | `DAC_OUT0` / `DAC_OUT1`（`DACC_R12DH` + 单路 32-bit DMA）|
| TJC 串口屏 | PA2 (TX) / PA3 (RX) | `USART1`（上电 9600 握手后自动切 115200）|
| 调试串口 | PA9 (TX) / PA10 (RX) | `USART0`（115200：`s` 启动，`+/-` 调相，`f` 切字库）|

## 整体方案

- **采集**：TIMER2 TRGO 触发 ADC0 单通道（2 MS/s，4096 点）→ DMA1_CH0 非循环 + 传输完成中断 → `g_adc_buf`；`adc_capture_blocking()` 带超时阻塞，主循环最多重试 3 次。
- **分析**（`dsp_analyze_run`）：去均值 + Hann 窗 → `arm_rfft_fast_f32`(4096) → 功率谱 15~110 kHz 内取两个峰（0.12×pmax，间隔 >4 bin）→ 相位差法两次迭代细化频率（远优于 488.28 Hz 栅格）→ 相量 DFT 得幅值 + 3/5 次谐波比判 SIN/TRI（含三角波对 B 的串扰补偿）→ `plan_output` 用 GCD / 谐波关系 / 有理逼近（q≤20）求公共基频 `base_hz` 与整数比 `ka:kb`。
- **重建**：`wave_gen_start` 搜最优 TIMER5 分频 `P` 与表长 `M`（`R` 个周期拼表），生成 `g_dac_tab[]`（低 16 位 A′，高 16 位 B′，B′ 加 `phase/360` 偏移）→ DMA0_CH5 循环搬运 → DAC0/DAC1 并发输出。
- **HMI**：界面全部由固件用 `fill/draw/line/xstr/cirs/cls` 绘制（800×480：标题+状态灯、双参数卡、相位滑块、8 按钮、DUAL WAVE / FFT SPEC 绘图区）；启动多波特率探测后切 115200，`bkcmd=0`、`sendxy=1`，解析 `0x67 xH xL yH yL 0x01 FF FF FF` 触摸帧。
- **构建**：XMake + ARM LLVM clang，cortex-m4 hard-float，`gd32f470xE_flash.ld`，只编外设与 DSP 用到的源文件，构建后清理中间产物并打印 size。

## 文件管理

```
User/                       ← 全部应用代码
├─ main.c                   主流程：初始化 + 轮询触摸/串口，状态机 do_separate/apply_output/set_phase
├─ app_config.h             所有参数集中：ADC/DAC、频段门限、PHASE_STEP/MAX、波特率
├─ adc_capture.[ch]         ADC+TIMER2+DMA1_CH0 采集，g_adc_buf，DMA 中断
├─ dsp_analyze.[ch]         FFT/选峰/细化/波形判别/基频规划，输出 ana_result_t，暴露 s_pow
├─ wave_gen.[ch]            波形表生成 + DAC/DMA/TIMER5 输出（wave_cfg_t 入，wave_info_t 出）
├─ tjc_ui.[ch]              绘制/局部重绘/触摸命中，返回 ui_action_t
├─ uart_port.[ch]           双串口封装（tjc_cmd(f)、tjc_poll_touch、dbg_printf、fmt_fixed）
├─ systick.[ch]             millis()/delay_1ms()
└─ gd32f4xx_it.c/h、gd32f4xx_libopt.h
```

分层：驱动（adc_capture / wave_gen / uart_port）→ 算法（dsp_analyze，无 IO）→ 界面（tjc_ui，只发串口命令）→ 应用（main 只做编排与状态）。

## 数据流

1. `ADC(PC0) → DMA1_CH0 → g_adc_buf[4096] → FTF 中断 → s_done → adc_capture_blocking()`
2. `g_adc_buf → dsp_analyze_run → ana_result_t s_res`（fa/fb_meas、type_a/b、base_hz、ka/kb、fa/fb_out、err）
3. `s_res + s_phase → wave_cfg_t → wave_gen_start() → g_dac_tab[M] + TIMER5/DMA0_CH5 → DAC0=A′、DAC1=B′`，回填 `wave_info_t`
4. `s_res/s_info/s_phase → tjc_ui_* → USART1 → 屏`；反向 `触摸 → USART1 RX 环形缓冲(ISR) → tjc_poll_touch → tjc_ui_on_touch → ui_action_t → main`
5. 旁路：`s_pow` 直供 FFT 柱图、`g_dac_tab` 直供双路波形；`dbg_printf → USART0` 日志，`dbg_getc` 与触摸共用动作分支
