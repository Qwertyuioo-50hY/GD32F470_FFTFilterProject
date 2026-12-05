#ifndef ADC_CAPTURE_H
#define ADC_CAPTURE_H

#include <stdint.h>
#include <stdbool.h>
#include "app_config.h"

extern uint16_t g_adc_buf[ADC_N];

void     adc_capture_init(void);
bool     adc_capture_blocking(uint32_t timeout_ms);
uint32_t timer_apb1_clock(void);

#endif
