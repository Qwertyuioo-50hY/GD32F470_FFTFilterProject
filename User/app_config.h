#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ADC0_IN10 (PC0) 采样配置 */
#define ADC_FS_HZ               2000000U
#define ADC_N                   4096U
#define ADC_GPIO_RCU            RCU_GPIOC
#define ADC_GPIO_PORT           GPIOC
#define ADC_GPIO_PIN            GPIO_PIN_0
#define ADC_CHANNEL             ADC_CHANNEL_10
#define ADC_SAMPLE_TIME         ADC_SAMPLETIME_3

/* DAC0 (PA4/PA5) 输出配置 */
#define DAC_FS_MAX_HZ           600000U
#define DAC_MIN_PTS_PER_PERIOD  10U
#define DAC_TABLE_MAX           4096U
#define DAC_VREF_MV             3300U
#define DAC_OUT_VPP_MV          1200U

/* FFT 分析门限 */
#define FREQ_MIN_HZ             15000.0f
#define FREQ_MAX_HZ             110000.0f
#define FREQ_GRID_HZ            5000.0f
#define FREQ_SNAP_TOL_HZ        30.0f
#define HARMONIC_TOL_HZ         150.0f
#define CAPTURE_RETRY           3U

/* 串口与调相参数 */
#define TJC_BAUD                9600U
#define DEBUG_BAUD              115200U
#define PHASE_STEP_DEG          5U
#define PHASE_MAX_DEG           180U

#endif
