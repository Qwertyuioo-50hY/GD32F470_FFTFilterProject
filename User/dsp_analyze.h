#ifndef DSP_ANALYZE_H
#define DSP_ANALYZE_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    WAVE_SINE = 0,
    WAVE_TRI  = 1,
} wave_t;

typedef enum {
    ANA_OK = 0,
    ANA_ERR_NO_SIGNAL,
    ANA_ERR_PEAKS,
    ANA_ERR_RANGE,
    ANA_ERR_TIMEOUT,
    ANA_ERR_ADC_RAIL,
} ana_err_t;

typedef struct {
    ana_err_t err;
    bool      clipped;
    uint16_t  adc_min, adc_max;
    float     fa_meas, fb_meas;
    float     amp_a, amp_b;
    float     harm_a, harm_b;
    wave_t    type_a, type_b;
    float     base_hz;
    uint32_t  ka, kb;
    float     fa_out, fb_out;
} ana_result_t;

void         dsp_analyze_init(void);
void         dsp_analyze_run(const uint16_t *adc, ana_result_t *res);
const float *dsp_analyze_spectrum(uint32_t *num_bins, float *df_hz);

#endif
