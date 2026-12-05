#include <stdio.h>
#include <math.h>
#include "app_config.h"
#include "systick.h"
#include "uart_port.h"
#include "tjc_ui.h"

#define RGB565(r, g, b) ((uint16_t)(((((uint32_t)(r) & 0xF8U) << 8) | \
                                     (((uint32_t)(g) & 0xFCU) << 3) | \
                                     (((uint32_t)(b) & 0xF8U) >> 3))))

#define COL_BG          RGB565(10,  16,  28)
#define COL_HEADER      RGB565(16,  26,  44)
#define COL_CARD        RGB565(18,  29,  48)
#define COL_PLOT_BG     RGB565(8,   13,  22)
#define COL_BTN         RGB565(26,  42,  68)
#define COL_BTN_ACT     RGB565(36, 126, 255)
#define COL_BORDER      RGB565(48,  74, 114)
#define COL_GRID        RGB565(22,  36,  58)
#define COL_GRID_ZERO   RGB565(44,  68, 102)
#define COL_TEXT        RGB565(236, 244, 255)
#define COL_MUTED       RGB565(128, 152, 186)
#define COL_CHA         RGB565(0,   228, 255)
#define COL_CHB         RGB565(255, 178,   0)
#define COL_SPEC        RGB565(0,   230, 128)
#define COL_OK          RGB565(0,   220, 108)
#define COL_WARN        RGB565(255, 196,  24)
#define COL_ERR         RGB565(255,  76,  92)

#define PLOT_CARD_X     12U
#define PLOT_CARD_Y     52U
#define PLOT_CARD_W     496U
#define PLOT_CARD_H     340U
#define PLOT_X          24U
#define PLOT_Y          96U
#define PLOT_W          472U
#define PLOT_H          282U
#define PLOT_MID_Y      (PLOT_Y + PLOT_H / 2U)

#define CARD_X          518U
#define CARD_W          270U
#define CARD_A_Y        52U
#define CARD_A_H        112U
#define CARD_B_Y        172U
#define CARD_B_H        112U
#define CARD_PH_Y       292U
#define CARD_PH_H       100U

#define SLIDER_X        532U
#define SLIDER_Y        360U
#define SLIDER_W        242U
#define BAR_Y           402U
#define BAR_H           66U

typedef struct {
    uint16_t x, y, w, h;
    const char *label;
    uint16_t bg;
    ui_action_type_t act;
    int16_t arg;
} btn_t;

static const btn_t s_btns[] = {
    {  12U, BAR_Y, 192U, BAR_H, "RUN / SEPARATE", COL_BTN_ACT, UI_ACT_START,         0 },
    { 214U, BAR_Y,  74U, BAR_H, "-15",            COL_BTN,     UI_ACT_DELTA_PHASE, -15 },
    { 296U, BAR_Y,  74U, BAR_H, "-5",             COL_BTN,     UI_ACT_DELTA_PHASE,  -5 },
    { 378U, BAR_Y,  74U, BAR_H, "0 deg",          COL_BTN,     UI_ACT_SET_PHASE,     0 },
    { 460U, BAR_Y,  74U, BAR_H, "90 deg",         COL_BTN,     UI_ACT_SET_PHASE,    90 },
    { 542U, BAR_Y,  78U, BAR_H, "180 deg",        COL_BTN,     UI_ACT_SET_PHASE,   180 },
    { 628U, BAR_Y,  74U, BAR_H, "+5",             COL_BTN,     UI_ACT_DELTA_PHASE,   5 },
    { 710U, BAR_Y,  78U, BAR_H, "+15",            COL_BTN,     UI_ACT_DELTA_PHASE,  15 },
};

static uint8_t      s_font_id    = 0U;
static bool         s_fft_mode   = false;
static bool         s_has_data   = false;
static ana_result_t s_res;
static wave_info_t  s_info;
static uint32_t     s_phase;
static ui_state_t   s_state      = UI_STATE_IDLE;
static char         s_msg[28]    = "IDLE";

static inline void g_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t c)
{
    tjc_cmdf("fill %u,%u,%u,%u,%u", x, y, w, h, c);
}

static inline void g_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t c)
{
    tjc_cmdf("draw %u,%u,%u,%u,%u", x, y, (uint16_t)(x + w - 1U), (uint16_t)(y + h - 1U), c);
}

static inline void g_box(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t bg, uint16_t bd)
{
    g_fill(x, y, w, h, bg);
    g_rect(x, y, w, h, bd);
}

static inline void g_line(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t c)
{
    tjc_cmdf("line %u,%u,%u,%u,%u", x1, y1, x2, y2, c);
}

static inline void g_text(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                          uint16_t fg, uint16_t bg, uint8_t xcen, const char *s)
{
    tjc_cmdf("xstr %u,%u,%u,%u,%u,%u,%u,%u,1,1,\"%s\"", x, y, w, h, s_font_id, fg, bg, xcen, s);
}

static void draw_status(void)
{
    uint16_t col = (s_state == UI_STATE_DONE)     ? COL_OK :
                   (s_state == UI_STATE_SAMPLING) ? COL_WARN :
                   (s_state == UI_STATE_ERROR)    ? COL_ERR : COL_CHA;
    g_fill(600U, 6U, 190U, 32U, COL_HEADER);
    tjc_cmdf("cirs 612,22,6,%u", col);
    g_text(624U, 8U, 164U, 28U, col, COL_HEADER, 0U, s_msg);
}

static void draw_tabs(void)
{
    uint16_t bw = s_fft_mode ? COL_BTN : COL_BTN_ACT;
    uint16_t bf = s_fft_mode ? COL_BTN_ACT : COL_BTN;
    g_box(22U,  58U, 132U, 30U, bw, COL_BORDER);
    g_text(24U, 60U, 128U, 26U, COL_TEXT, bw, 1U, "DUAL WAVE");
    g_box(162U, 58U, 132U, 30U, bf, COL_BORDER);
    g_text(164U, 60U, 128U, 26U, COL_TEXT, bf, 1U, "FFT SPEC");
    g_text(304U, 60U, 194U, 26U, COL_MUTED, COL_CARD, 2U,
           s_fft_mode ? "0~120kHz MAG" : "A':CYN  B':AMB");
}

static void draw_plot(void)
{
    g_box(PLOT_X, PLOT_Y, PLOT_W, PLOT_H, COL_PLOT_BG, COL_BORDER);
    for(uint16_t i = 1U; i < 8U; i++) {
        uint16_t gx = PLOT_X + (PLOT_W * i) / 8U;
        g_line(gx, PLOT_Y + 1U, gx, PLOT_Y + PLOT_H - 2U, COL_GRID);
    }
    for(uint16_t i = 1U; i < 4U; i++) {
        uint16_t gy = PLOT_Y + (PLOT_H * i) / 4U;
        g_line(PLOT_X + 1U, gy, PLOT_X + PLOT_W - 2U, gy, (i == 2U) ? COL_GRID_ZERO : COL_GRID);
    }

    if(!s_has_data) {
        g_text(PLOT_X + 80U, PLOT_MID_Y - 16U, 312U, 32U, COL_MUTED, COL_PLOT_BG, 1U, "PRESS [RUN] TO CAPTURE");
        return;
    }

    if(!s_fft_mode) {
        uint32_t tab_len = 0U;
        const uint32_t *tab = wave_gen_table(&tab_len);
        if(tab_len < 2U) return;

        uint32_t total_ka = s_res.ka * s_info.table_periods;
        if(total_ka == 0U) total_ka = 1U;
        uint32_t span = (tab_len * 2U) / total_ka;
        if(span < 8U) span = tab_len;

        const uint32_t segs = 94U;
        uint16_t px = PLOT_X + 2U, pya = PLOT_MID_Y, pyb = PLOT_MID_Y;
        for(uint32_t s = 0U; s <= segs; s++) {
            uint32_t packed = tab[((s * span) / segs) % tab_len];
            int32_t ya = (int32_t)PLOT_MID_Y - (((int32_t)(packed & 0x0FFFU) - 2048) * 115) / 800;
            int32_t yb = (int32_t)PLOT_MID_Y - (((int32_t)((packed >> 16) & 0x0FFFU) - 2048) * 115) / 800;
            if(ya < (int32_t)(PLOT_Y + 4U)) ya = PLOT_Y + 4U;
            if(ya > (int32_t)(PLOT_Y + PLOT_H - 5U)) ya = PLOT_Y + PLOT_H - 5U;
            if(yb < (int32_t)(PLOT_Y + 4U)) yb = PLOT_Y + 4U;
            if(yb > (int32_t)(PLOT_Y + PLOT_H - 5U)) yb = PLOT_Y + PLOT_H - 5U;

            uint16_t cx = (uint16_t)(PLOT_X + 2U + (s * (PLOT_W - 6U)) / segs);
            if(s > 0U) {
                g_line(px, pya, cx, (uint16_t)ya, COL_CHA);
                g_line(px, pyb, cx, (uint16_t)yb, COL_CHB);
            }
            px = cx; pya = (uint16_t)ya; pyb = (uint16_t)yb;
        }
    } else {
        uint32_t nbins = 0U;
        float df = 488.28f;
        const float *pow_spec = dsp_analyze_spectrum(&nbins, &df);
        uint32_t max_bin = (uint32_t)(120000.0f / df);
        if(max_bin >= nbins) max_bin = nbins - 1U;
        if(max_bin < 10U) return;

        float pmax = 1e-6f;
        for(uint32_t k = 2U; k <= max_bin; k++) {
            float a = sqrtf(pow_spec[k]);
            if(a > pmax) pmax = a;
        }

        const uint32_t cols = 92U;
        uint16_t base_y = PLOT_Y + PLOT_H - 4U;
        for(uint32_t c = 0U; c < cols; c++) {
            uint32_t b0 = 1U + (c * max_bin) / cols;
            uint32_t b1 = 1U + ((c + 1U) * max_bin) / cols;
            if(b1 <= b0) b1 = b0 + 1U;
            float peak = 0.0f;
            for(uint32_t k = b0; k < b1 && k <= max_bin; k++) {
                float a = sqrtf(pow_spec[k]);
                if(a > peak) peak = a;
            }
            uint16_t bh = (uint16_t)((peak / pmax) * (float)(PLOT_H - 28U));
            if(bh > 1U) g_fill((uint16_t)(PLOT_X + 4U + c * 5U), (uint16_t)(base_y - bh), 3U, bh, COL_SPEC);
        }

        uint16_t xa = (uint16_t)(PLOT_X + 4U + (uint32_t)(s_res.fa_meas / 120000.0f * (float)(cols * 5U)));
        uint16_t xb = (uint16_t)(PLOT_X + 4U + (uint32_t)(s_res.fb_meas / 120000.0f * (float)(cols * 5U)));
        if(xa > PLOT_X + 6U && xa < PLOT_X + PLOT_W - 24U) {
            g_line(xa, PLOT_Y + 6U, xa, base_y, COL_CHA);
            g_text(xa - 6U, PLOT_Y + 6U, 24U, 20U, COL_CHA, COL_PLOT_BG, 1U, "A");
        }
        if(xb > PLOT_X + 6U && xb < PLOT_X + PLOT_W - 24U) {
            g_line(xb, PLOT_Y + 6U, xb, base_y, COL_CHB);
            g_text(xb - 6U, PLOT_Y + 6U, 24U, 20U, COL_CHB, COL_PLOT_BG, 1U, "B");
        }
    }
}

static void draw_cards(void)
{
    char f1[20], f2[20], line[40];

    g_box(CARD_X, CARD_A_Y, CARD_W, CARD_A_H, COL_CARD, COL_BORDER);
    g_fill(CARD_X, CARD_A_Y, 5U, CARD_A_H, COL_CHA);
    g_text(CARD_X + 14U, CARD_A_Y + 8U, 150U, 24U, COL_CHA, COL_CARD, 0U, "CH-A' (PA4)");

    g_box(CARD_X, CARD_B_Y, CARD_W, CARD_B_H, COL_CARD, COL_BORDER);
    g_fill(CARD_X, CARD_B_Y, 5U, CARD_B_H, COL_CHB);
    g_text(CARD_X + 14U, CARD_B_Y + 8U, 150U, 24U, COL_CHB, COL_CARD, 0U, "CH-B' (PA5)");

    if(!s_has_data) {
        g_text(CARD_X + 14U, CARD_A_Y + 44U, 240U, 30U, COL_MUTED, COL_CARD, 0U, "---.--- kHz");
        g_text(CARD_X + 14U, CARD_B_Y + 44U, 240U, 30U, COL_MUTED, COL_CARD, 0U, "---.--- kHz");
        return;
    }

    g_box(CARD_X + CARD_W - 76U, CARD_A_Y + 8U, 66U, 24U, COL_PLOT_BG, COL_CHA);
    g_text(CARD_X + CARD_W - 74U, CARD_A_Y + 10U, 62U, 20U, COL_CHA, COL_PLOT_BG, 1U,
           (s_res.type_a == WAVE_TRI) ? "TRI" : "SIN");
    snprintf(line, sizeof(line), "%s kHz", fmt_fixed(f1, s_info.fa_real / 1000.0f, 3));
    g_text(CARD_X + 14U, CARD_A_Y + 40U, 244U, 32U, COL_TEXT, COL_CARD, 0U, line);
    snprintf(line, sizeof(line), "In:%sk  H:%s", fmt_fixed(f1, s_res.fa_meas / 1000.0f, 2), fmt_fixed(f2, s_res.harm_a, 3));
    g_text(CARD_X + 14U, CARD_A_Y + 78U, 244U, 24U, COL_MUTED, COL_CARD, 0U, line);

    g_box(CARD_X + CARD_W - 76U, CARD_B_Y + 8U, 66U, 24U, COL_PLOT_BG, COL_CHB);
    g_text(CARD_X + CARD_W - 74U, CARD_B_Y + 10U, 62U, 20U, COL_CHB, COL_PLOT_BG, 1U,
           (s_res.type_b == WAVE_TRI) ? "TRI" : "SIN");
    snprintf(line, sizeof(line), "%s kHz", fmt_fixed(f1, s_info.fb_real / 1000.0f, 3));
    g_text(CARD_X + 14U, CARD_B_Y + 40U, 244U, 32U, COL_TEXT, COL_CARD, 0U, line);
    snprintf(line, sizeof(line), "In:%sk  %lu:%lu", fmt_fixed(f1, s_res.fb_meas / 1000.0f, 2),
             (unsigned long)s_res.kb, (unsigned long)s_res.ka);
    g_text(CARD_X + 14U, CARD_B_Y + 78U, 244U, 24U, COL_MUTED, COL_CARD, 0U, line);
}

static void draw_phase(bool full_box)
{
    char pbuf[24];
    if(full_box) {
        g_box(CARD_X, CARD_PH_Y, CARD_W, CARD_PH_H, COL_CARD, COL_BORDER);
        g_text(CARD_X + 14U, CARD_PH_Y + 8U, 150U, 24U, COL_MUTED, COL_CARD, 0U, "PHASE (B'-A')");
    }
    snprintf(pbuf, sizeof(pbuf), "%lu deg", (unsigned long)s_phase);
    g_text(CARD_X + 158U, CARD_PH_Y + 6U, 102U, 28U, COL_CHB, COL_CARD, 2U, pbuf);

    g_fill(SLIDER_X, SLIDER_Y - 24U, SLIDER_W, 44U, COL_CARD);
    g_box(SLIDER_X, SLIDER_Y - 14U, SLIDER_W, 18U, COL_PLOT_BG, COL_BORDER);
    uint16_t fw = (uint16_t)((s_phase * (SLIDER_W - 4U)) / PHASE_MAX_DEG);
    if(fw > 0U) g_fill(SLIDER_X + 2U, SLIDER_Y - 12U, fw, 14U, COL_BTN_ACT);
    tjc_cmdf("cirs %u,%u,8,%u", (unsigned)(SLIDER_X + 2U + fw), (unsigned)(SLIDER_Y - 5U), COL_CHB);
    g_text(SLIDER_X, SLIDER_Y + 6U, 40U, 18U, COL_MUTED, COL_CARD, 0U, "0");
    g_text(SLIDER_X + 100U, SLIDER_Y + 6U, 42U, 18U, COL_MUTED, COL_CARD, 1U, "90");
    g_text(SLIDER_X + SLIDER_W - 48U, SLIDER_Y + 6U, 48U, 18U, COL_MUTED, COL_CARD, 2U, "180");
}

static void draw_all(void)
{
    char fbuf[16];
    tjc_cmdf("cls %u", COL_BG);
    delay_1ms(15);

    g_fill(0U, 0U, TJC_LCD_W, 44U, COL_HEADER);
    g_line(0U, 43U, TJC_LCD_W - 1U, 43U, COL_BORDER);
    g_text(14U, 7U, 380U, 30U, COL_TEXT, COL_HEADER, 0U, "GD32F470 FFT SEPARATOR");
    snprintf(fbuf, sizeof(fbuf), "FONT:%u", (unsigned)s_font_id);
    g_box(470U, 7U, 114U, 30U, COL_BTN, COL_BORDER);
    g_text(472U, 9U, 110U, 26U, COL_CHA, COL_BTN, 1U, fbuf);
    draw_status();

    g_box(PLOT_CARD_X, PLOT_CARD_Y, PLOT_CARD_W, PLOT_CARD_H, COL_CARD, COL_BORDER);
    draw_tabs();
    draw_plot();
    draw_cards();
    draw_phase(true);

    for(uint32_t i = 0U; i < sizeof(s_btns) / sizeof(s_btns[0]); i++) {
        g_box(s_btns[i].x, s_btns[i].y, s_btns[i].w, s_btns[i].h, s_btns[i].bg, COL_BORDER);
        g_text(s_btns[i].x + 3U, s_btns[i].y + 16U, s_btns[i].w - 6U, 34U, COL_TEXT, s_btns[i].bg, 1U, s_btns[i].label);
    }
}

void tjc_ui_init(uint32_t init_phase_deg)
{
    s_phase = init_phase_deg;
    uint32_t baud = tjc_connect(TJC_WORK_BAUD);
    dbg_printf("[TJC] active baud=%lu\r\n", (unsigned long)baud);
    draw_all();
}

void tjc_ui_set_status(ui_state_t st, const char *msg)
{
    s_state = st;
    snprintf(s_msg, sizeof(s_msg), "%s", msg ? msg : "");
    draw_status();
}

void tjc_ui_update_result(const ana_result_t *res, const wave_info_t *info,
                          uint32_t phase_deg, uint32_t elapsed_ms)
{
    s_res      = *res;
    s_info     = *info;
    s_phase    = phase_deg;
    s_has_data = (res->err == ANA_OK);
    s_state    = UI_STATE_DONE;
    snprintf(s_msg, sizeof(s_msg), "DONE %lums", (unsigned long)elapsed_ms);

    draw_status();
    draw_cards();
    draw_phase(false);
    draw_plot();
}

void tjc_ui_update_phase(uint32_t phase_deg, bool has_output)
{
    s_phase = phase_deg;
    draw_phase(false);
    if(has_output && s_has_data && !s_fft_mode) draw_plot();
}

void tjc_ui_cycle_font(void)
{
    s_font_id = (uint8_t)((s_font_id + 1U) & 0x07U);
    draw_all();
}

static inline bool in_rect(uint16_t px, uint16_t py, uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    return (px >= x) && (px < (uint16_t)(x + w)) && (py >= y) && (py < (uint16_t)(y + h));
}

ui_action_t tjc_ui_on_touch(uint16_t x, uint16_t y)
{
    ui_action_t act = { UI_ACT_NONE, 0 };

    if(in_rect(x, y, 470U, 2U, 118U, 40U)) {
        tjc_ui_cycle_font();
        return act;
    }
    if(in_rect(x, y, 20U, 54U, 136U, 36U)) {
        if(s_fft_mode) { s_fft_mode = false; draw_tabs(); draw_plot(); }
        return act;
    }
    if(in_rect(x, y, 160U, 54U, 136U, 36U)) {
        if(!s_fft_mode) { s_fft_mode = true; draw_tabs(); draw_plot(); }
        return act;
    }
    if(in_rect(x, y, SLIDER_X - 6U, SLIDER_Y - 24U, SLIDER_W + 12U, 44U)) {
        int32_t rel = (int32_t)x - (int32_t)SLIDER_X;
        if(rel < 0) rel = 0;
        if(rel > (int32_t)SLIDER_W) rel = (int32_t)SLIDER_W;
        act.type    = UI_ACT_SET_PHASE;
        act.arg_deg = (rel * (int32_t)PHASE_MAX_DEG + (int32_t)(SLIDER_W / 2U)) / (int32_t)SLIDER_W;
        return act;
    }
    for(uint32_t i = 0U; i < sizeof(s_btns) / sizeof(s_btns[0]); i++) {
        if(in_rect(x, y, s_btns[i].x, s_btns[i].y, s_btns[i].w, s_btns[i].h)) {
            act.type    = s_btns[i].act;
            act.arg_deg = s_btns[i].arg;
            return act;
        }
    }
    return act;
}
