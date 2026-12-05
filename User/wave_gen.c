#include <math.h>
#include "gd32f4xx.h"
#include "adc_capture.h"
#include "wave_gen.h"

/* 低 16 位 DAC_OUT0 (A')，高 16 位 DAC_OUT1 (B') */
uint32_t g_dac_tab[DAC_TABLE_MAX] __attribute__((aligned(4)));
static uint32_t s_dac_len;

void wave_gen_init(void)
{
    timer_parameter_struct tp;

    rcu_periph_clock_enable(RCU_GPIOA);
    rcu_periph_clock_enable(RCU_DAC);
    rcu_periph_clock_enable(RCU_DMA0);
    rcu_periph_clock_enable(RCU_TIMER5);

    gpio_mode_set(GPIOA, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_4 | GPIO_PIN_5);

    dac_deinit(DAC0);
    dac_trigger_source_config(DAC0, DAC_OUT0, DAC_TRIGGER_T5_TRGO);
    dac_trigger_source_config(DAC0, DAC_OUT1, DAC_TRIGGER_T5_TRGO);
    dac_trigger_enable(DAC0, DAC_OUT0);
    dac_trigger_enable(DAC0, DAC_OUT1);
    dac_wave_mode_config(DAC0, DAC_OUT0, DAC_WAVE_DISABLE);
    dac_wave_mode_config(DAC0, DAC_OUT1, DAC_WAVE_DISABLE);
    dac_concurrent_output_buffer_enable(DAC0);
    dac_concurrent_data_set(DAC0, DAC_ALIGN_12B_R, 2048U, 2048U);
    dac_concurrent_enable(DAC0);

    timer_deinit(TIMER5);
    timer_struct_para_init(&tp);
    tp.period = 199U;
    timer_init(TIMER5, &tp);
    timer_auto_reload_shadow_enable(TIMER5);
    timer_master_output_trigger_source_select(TIMER5, TIMER_TRI_OUT_SRC_UPDATE);
}

static float shape(wave_t t, float u)
{
    if(t == WAVE_SINE) return sinf(6.28318530718f * u);
    if(u < 0.25f)      return 4.0f * u;
    if(u < 0.75f)      return 2.0f - 4.0f * u;
    return 4.0f * u - 4.0f;
}

static void choose_timing(float ftim_f, const wave_cfg_t *c, uint32_t *P_out, uint32_t *M_out, uint32_t *R_out)
{
    double ftim = (double)ftim_f;
    double base = (double)c->base_hz;
    double fb   = base * (double)c->kb;
    uint32_t p_min = (uint32_t)ceil(ftim / (double)DAC_FS_MAX_HZ);
    uint32_t p_max = (uint32_t)floor(ftim / ((double)DAC_MIN_PTS_PER_PERIOD * fb));
    uint32_t bestP = 0, bestM = 0, bestR = 1;
    double best_err = 1e30;

    if(p_max < p_min) p_max = p_min;
    if(p_max > p_min + 400U) p_max = p_min + 400U;

    for(uint32_t R = 1U; R <= 16U; R++) {
        double base_r = base / (double)R;
        for(uint32_t P = p_min; P <= p_max; P++) {
            double m = round(ftim / (base_r * (double)P));
            if(m < 2.0 || m > (double)DAC_TABLE_MAX) continue;
            double err = fabs((double)R * ftim / ((double)P * m) - base);
            if(err < best_err - 1e-3) {
                best_err = err; bestP = P; bestM = (uint32_t)m; bestR = R;
            }
        }
        if(best_err < 1e-3) break;
    }
    if(bestP == 0U) { bestP = p_min; bestM = DAC_TABLE_MAX; }
    *P_out = bestP; *M_out = bestM; *R_out = bestR;
}

void wave_gen_start(const wave_cfg_t *c, wave_info_t *info)
{
    dma_single_data_parameter_struct dp;
    float ftim = (float)timer_apb1_clock();
    uint32_t P, M, R;
    const float half = 0.5f * (float)DAC_OUT_VPP_MV / (float)DAC_VREF_MV * 4095.0f;
    float ph_b = (float)c->phase_deg / 360.0f;

    wave_gen_stop();
    choose_timing(ftim, c, &P, &M, &R);
    uint32_t ka = c->ka * R, kb = c->kb * R;

    for(uint32_t n = 0; n < M; n++) {
        float ua = (float)((ka * n) % M) / (float)M;
        float ub = (float)((kb * n) % M) / (float)M + ph_b;
        if(ub >= 1.0f) ub -= 1.0f;
        uint16_t va = (uint16_t)lroundf(2048.0f + half * shape(c->type_a, ua)) & 0x0FFFU;
        uint16_t vb = (uint16_t)lroundf(2048.0f + half * shape(c->type_b, ub)) & 0x0FFFU;
        g_dac_tab[n] = ((uint32_t)vb << 16) | (uint32_t)va;
    }
    s_dac_len = M;

    dac_flag_clear(DAC0, DAC_FLAG_DDUDR0 | DAC_FLAG_DDUDR1);
    dma_deinit(DMA0, DMA_CH5);
    dma_single_data_para_struct_init(&dp);
    dp.periph_addr         = (uint32_t)&DACC_R12DH(DAC0);
    dp.periph_inc          = DMA_PERIPH_INCREASE_DISABLE;
    dp.memory0_addr        = (uint32_t)g_dac_tab;
    dp.memory_inc          = DMA_MEMORY_INCREASE_ENABLE;
    dp.periph_memory_width = DMA_PERIPH_WIDTH_32BIT;
    dp.circular_mode       = DMA_CIRCULAR_MODE_ENABLE;
    dp.direction           = DMA_MEMORY_TO_PERIPH;
    dp.number              = M;
    dp.priority            = DMA_PRIORITY_ULTRA_HIGH;
    dma_single_data_mode_init(DMA0, DMA_CH5, &dp);
    dma_channel_subperipheral_select(DMA0, DMA_CH5, DMA_SUBPERI7);

    DACC_R12DH(DAC0) = g_dac_tab[M - 1U];
    timer_autoreload_value_config(TIMER5, P - 1U);
    timer_event_software_generate(TIMER5, TIMER_EVENT_SRC_UPG);
    timer_flag_clear(TIMER5, TIMER_FLAG_UP);
    timer_counter_value_config(TIMER5, 0U);

    dma_channel_enable(DMA0, DMA_CH5);
    dac_dma_enable(DAC0, DAC_OUT0);
    timer_enable(TIMER5);

    if(info) {
        info->timer_period  = P;
        info->table_len     = M;
        info->table_periods = R;
        info->dac_fs        = ftim / (float)P;
        info->fa_real       = ftim / ((float)P * (float)M) * (float)ka;
        info->fb_real       = ftim / ((float)P * (float)M) * (float)kb;
    }
}

void wave_gen_stop(void)
{
    timer_disable(TIMER5);
    dac_dma_disable(DAC0, DAC_OUT0);
    dac_dma_disable(DAC0, DAC_OUT1);
    dma_channel_disable(DMA0, DMA_CH5);

    dac_trigger_disable(DAC0, DAC_OUT0);
    dac_trigger_disable(DAC0, DAC_OUT1);
    dac_concurrent_data_set(DAC0, DAC_ALIGN_12B_R, 2048U, 2048U);
    dac_trigger_enable(DAC0, DAC_OUT0);
    dac_trigger_enable(DAC0, DAC_OUT1);
}

const uint32_t *wave_gen_table(uint32_t *len)
{
    if(len) *len = s_dac_len;
    return g_dac_tab;
}
