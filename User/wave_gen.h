#ifndef WAVE_GEN_H
#define WAVE_GEN_H

#include <stdint.h>
#include "app_config.h"
#include "dsp_analyze.h"

typedef struct {
    wave_t   type_a, type_b;
    float    base_hz;
    uint32_t ka, kb;
    uint32_t phase_deg;
} wave_cfg_t;

typedef struct {
    uint32_t timer_period;
    uint32_t table_len;
    uint32_t table_periods;
    float    dac_fs;
    float    fa_real, fb_real;
} wave_info_t;

extern uint32_t g_dac_tab[DAC_TABLE_MAX];

void            wave_gen_init(void);
void            wave_gen_start(const wave_cfg_t *cfg, wave_info_t *info);
void            wave_gen_stop(void);
const uint32_t *wave_gen_table(uint32_t *len);

#endif
