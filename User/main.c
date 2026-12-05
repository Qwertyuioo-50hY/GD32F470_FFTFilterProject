#include <stdio.h>
#include "gd32f4xx.h"
#include "systick.h"
#include "app_config.h"
#include "adc_capture.h"
#include "dsp_analyze.h"
#include "wave_gen.h"
#include "uart_port.h"
#include "tjc_ui.h"

static ana_result_t s_res;
static wave_cfg_t   s_cfg;
static wave_info_t  s_info;
static bool         s_output_on;
static uint32_t     s_phase_deg;

static const char *err_name(ana_err_t e)
{
    switch(e) {
    case ANA_OK:            return "OK";
    case ANA_ERR_NO_SIGNAL: return "NO SIGNAL";
    case ANA_ERR_PEAKS:     return "PEAK ERR";
    case ANA_ERR_RANGE:     return "RANGE ERR";
    case ANA_ERR_TIMEOUT:   return "ADC TIMEOUT";
    case ANA_ERR_ADC_RAIL:  return "ADC RAIL";
    default:                return "ERR";
    }
}

static void apply_output(void)
{
    s_cfg.type_a    = s_res.type_a;
    s_cfg.type_b    = s_res.type_b;
    s_cfg.base_hz   = s_res.base_hz;
    s_cfg.ka        = s_res.ka;
    s_cfg.kb        = s_res.kb;
    s_cfg.phase_deg = s_phase_deg;
    wave_gen_start(&s_cfg, &s_info);
    s_output_on = true;
}

static void do_separate(void)
{
    char f1[16], f2[16];
    uint32_t t0 = millis();

    tjc_ui_set_status(UI_STATE_SAMPLING, "SAMPLING...");
    wave_gen_stop();
    s_output_on = false;

    s_res.err = ANA_ERR_TIMEOUT;
    for(uint32_t i = 0; i < CAPTURE_RETRY; i++) {
        if(!adc_capture_blocking(100U)) {
            s_res.err = ANA_ERR_TIMEOUT;
            continue;
        }
        dsp_analyze_run(g_adc_buf, &s_res);
        if(s_res.err == ANA_OK) break;
    }

    uint32_t dt = millis() - t0;
    if(s_res.err == ANA_OK) {
        apply_output();
        tjc_ui_update_result(&s_res, &s_info, s_phase_deg, dt);
        dbg_printf("[OK %lums] A'=%sHz(%s) B'=%sHz(%s) ph=%lu\r\n",
                   (unsigned long)dt,
                   fmt_fixed(f1, s_info.fa_real, 1), (s_res.type_a == WAVE_TRI) ? "TRI" : "SIN",
                   fmt_fixed(f2, s_info.fb_real, 1), (s_res.type_b == WAVE_TRI) ? "TRI" : "SIN",
                   (unsigned long)s_phase_deg);
    } else {
        tjc_ui_set_status(UI_STATE_ERROR, err_name(s_res.err));
        dbg_printf("[ERR] %s (adc %u~%u)\r\n", err_name(s_res.err), s_res.adc_min, s_res.adc_max);
    }
}

static void set_phase(int32_t deg)
{
    if(deg < 0) deg = 0;
    if(deg > (int32_t)PHASE_MAX_DEG) deg = PHASE_MAX_DEG;
    deg = ((deg + (int32_t)(PHASE_STEP_DEG / 2U)) / (int32_t)PHASE_STEP_DEG) * (int32_t)PHASE_STEP_DEG;
    if(deg > (int32_t)PHASE_MAX_DEG) deg = PHASE_MAX_DEG;
    if((uint32_t)deg == s_phase_deg) return;

    s_phase_deg = (uint32_t)deg;
    if(s_output_on) apply_output();
    tjc_ui_update_phase(s_phase_deg, s_output_on);
    dbg_printf("phase=%lu\r\n", (unsigned long)s_phase_deg);
}

int main(void)
{
    uint16_t tx, ty;

    nvic_priority_group_set(NVIC_PRIGROUP_PRE2_SUB2);
    systick_config();
    dbg_init();
    tjc_init();
    adc_capture_init();
    dsp_analyze_init();
    wave_gen_init();

    dbg_printf("\r\nGD32F470 Ready (s=start, +/-=phase, f=font)\r\n");
    delay_1ms(600);
    tjc_ui_init(s_phase_deg);

    while(1) {
        if(tjc_poll_touch(&tx, &ty)) {
            ui_action_t act = tjc_ui_on_touch(tx, ty);
            if(act.type == UI_ACT_START)            do_separate();
            else if(act.type == UI_ACT_SET_PHASE)   set_phase(act.arg_deg);
            else if(act.type == UI_ACT_DELTA_PHASE) set_phase((int32_t)s_phase_deg + act.arg_deg);
        }

        int c = dbg_getc();
        if(c == 's' || c == 'S')      do_separate();
        else if(c == '+')             set_phase((int32_t)s_phase_deg + (int32_t)PHASE_STEP_DEG);
        else if(c == '-')             set_phase((int32_t)s_phase_deg - (int32_t)PHASE_STEP_DEG);
        else if(c == 'f' || c == 'F') tjc_ui_cycle_font();
    }
}
