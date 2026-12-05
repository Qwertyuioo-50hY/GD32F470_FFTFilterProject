#include <math.h>
#include <string.h>
#include "arm_math.h"
#include "app_config.h"
#include "dsp_analyze.h"

#define N        ADC_N
#define HALF_N   (ADC_N / 2U)
#define FS       ((float)ADC_FS_HZ)
#define DF       (FS / (float)N)
#define TWO_PI_F 6.28318530718f

typedef struct { float re, im; } cpx_t;

static float s_x[N];
static float s_win[N];
static float s_win_half[HALF_N];
static float s_fft_buf[N];
static float s_fft_out[N];
static float s_pow[N / 2U];
static float s_win_sum, s_win_half_sum;
static arm_rfft_fast_instance_f32 s_rfft;

void dsp_analyze_init(void)
{
    uint32_t i;
#if ADC_N == 4096
    arm_rfft_fast_init_4096_f32(&s_rfft);
#else
    arm_rfft_fast_init_f32(&s_rfft, N);
#endif
    s_win_sum = 0.0f;
    for(i = 0; i < N; i++) {
        s_win[i] = 0.5f - 0.5f * cosf(TWO_PI_F * (float)i / (float)N);
        s_win_sum += s_win[i];
    }
    s_win_half_sum = 0.0f;
    for(i = 0; i < HALF_N; i++) {
        s_win_half[i] = 0.5f - 0.5f * cosf(TWO_PI_F * (float)i / (float)HALF_N);
        s_win_half_sum += s_win_half[i];
    }
}

static cpx_t dft_at(uint32_t n0, uint32_t len, const float *w, float wsum, float f)
{
    float cyc_per_sample = f / FS;
    float yr = 0.0f, yi = 0.0f, c = 1.0f, s = 0.0f;
    float cw = cosf(TWO_PI_F * cyc_per_sample);
    float sw = sinf(TWO_PI_F * cyc_per_sample);
    uint32_t n;

    for(n = 0; n < len; n++) {
        if((n & 63U) == 0U) {
            float cyc = cyc_per_sample * (float)n;
            float ang = TWO_PI_F * (cyc - floorf(cyc));
            c = cosf(ang);
            s = sinf(ang);
        }
        float v = w[n] * s_x[n0 + n];
        yr += v * c;
        yi -= v * s;
        float c2 = c * cw - s * sw;
        s = s * cw + c * sw;
        c = c2;
    }
    cpx_t r = { -2.0f * yi / wsum, 2.0f * yr / wsum };
    return r;
}

static inline cpx_t phasor(float f)  { return dft_at(0U, N, s_win, s_win_sum, f); }
static inline float cabs_(cpx_t a)   { return sqrtf(a.re * a.re + a.im * a.im); }
static inline cpx_t csub(cpx_t a, cpx_t b) { cpx_t r = { a.re - b.re, a.im - b.im }; return r; }

static float refine_freq(float f0)
{
    float f = f0;
    const float T = (float)HALF_N / FS;
    for(int it = 0; it < 2; it++) {
        cpx_t s1 = dft_at(0U,     HALF_N, s_win_half, s_win_half_sum, f);
        cpx_t s2 = dft_at(HALF_N, HALF_N, s_win_half, s_win_half_sum, f);
        float re = s2.re * s1.re + s2.im * s1.im;
        float im = s2.im * s1.re - s2.re * s1.im;
        float dphi = atan2f(im, re) / TWO_PI_F;
        f = (roundf(f * T - dphi) + dphi) / T;
    }
    return f;
}

static cpx_t tri_harmonic(cpx_t x1, uint32_t h)
{
    float a   = cabs_(x1);
    float phi = atan2f(x1.im, x1.re);
    float sgn = (((h - 1U) / 2U) & 1U) ? -1.0f : 1.0f;
    float mag = sgn * a / (float)(h * h);
    cpx_t r = { mag * cosf((float)h * phi), mag * sinf((float)h * phi) };
    return r;
}

static cpx_t a_contribution(const ana_result_t *r, cpx_t xa1, float f)
{
    cpx_t zero = { 0.0f, 0.0f };
    if(r->type_a != WAVE_TRI) return zero;
    float hf = roundf(f / r->fa_meas);
    if(hf < 3.0f) return zero;
    uint32_t h = (uint32_t)hf;
    if(((h & 1U) == 0U) || (fabsf(f - hf * r->fa_meas) > HARMONIC_TOL_HZ)) return zero;
    return tri_harmonic(xa1, h);
}

static uint32_t gcd_u32(uint32_t a, uint32_t b)
{
    while(b) { uint32_t t = a % b; a = b; b = t; }
    return a;
}

static void plan_output(ana_result_t *r)
{
    float fa = r->fa_meas, fb = r->fb_meas;
    float fa_s = roundf(fa / FREQ_GRID_HZ) * FREQ_GRID_HZ;
    float fb_s = roundf(fb / FREQ_GRID_HZ) * FREQ_GRID_HZ;
    bool on_grid_a = fabsf(fa - fa_s) < FREQ_SNAP_TOL_HZ;
    bool on_grid_b = fabsf(fb - fb_s) < FREQ_SNAP_TOL_HZ;
    float ratio = fb / fa;
    float k = roundf(ratio);

    if(on_grid_a && on_grid_b) {
        uint32_t ia = (uint32_t)fa_s, ib = (uint32_t)fb_s;
        uint32_t g = gcd_u32(ia, ib);
        r->base_hz = (float)g;
        r->ka = ia / g;
        r->kb = ib / g;
    } else if((k >= 2.0f) && (fabsf(fb - k * fa) < HARMONIC_TOL_HZ)) {
        r->base_hz = on_grid_a ? fa_s : fa;
        r->ka = 1U;
        r->kb = (uint32_t)k;
    } else {
        uint32_t best_q = 1U;
        float best_err = 1e9f;
        for(uint32_t q = 1U; q <= 20U; q++) {
            float p = roundf(ratio * (float)q);
            float e = fabsf(ratio - p / (float)q);
            if(e < best_err - 1e-6f) { best_err = e; best_q = q; }
            if(e < 2e-4f) break;
        }
        r->base_hz = fa / (float)best_q;
        r->ka = best_q;
        r->kb = (uint32_t)roundf(ratio * (float)best_q);
    }
    r->fa_out = r->base_hz * (float)r->ka;
    r->fb_out = r->base_hz * (float)r->kb;
}

void dsp_analyze_run(const uint16_t *adc, ana_result_t *r)
{
    uint32_t i, k;
    float mean = 0.0f;
    uint16_t vmin = 0xFFFF, vmax = 0;

    memset(r, 0, sizeof(*r));
    for(i = 0; i < N; i++) {
        mean += (float)adc[i];
        if(adc[i] < vmin) vmin = adc[i];
        if(adc[i] > vmax) vmax = adc[i];
    }
    mean /= (float)N;
    r->clipped = (vmin == 0U) || (vmax >= 4095U);
    r->adc_min = vmin;
    r->adc_max = vmax;
    for(i = 0; i < N; i++) {
        s_x[i] = (float)adc[i] - mean;
        s_fft_buf[i] = s_x[i] * s_win[i];
    }
    if((vmax - vmin) < 40U) {
        r->err = (vmax >= 4000U || vmin <= 20U) ? ANA_ERR_ADC_RAIL : ANA_ERR_NO_SIGNAL;
        return;
    }

    arm_rfft_fast_f32(&s_rfft, s_fft_buf, s_fft_out, 0);
    s_pow[0] = 0.0f;
    for(k = 1; k < N / 2U; k++) {
        float re = s_fft_out[2U * k], im = s_fft_out[2U * k + 1U];
        s_pow[k] = re * re + im * im;
    }

    uint32_t kmin = (uint32_t)(FREQ_MIN_HZ / DF);
    uint32_t kmax = (uint32_t)(FREQ_MAX_HZ / DF);
    if(kmin < 2U) kmin = 2U;
    if(kmax > N / 2U - 2U) kmax = N / 2U - 2U;

    float pmax = 0.0f;
    for(k = kmin; k <= kmax; k++) {
        if(s_pow[k] > pmax) pmax = s_pow[k];
    }
    float thr = 0.12f * pmax;
    uint32_t pk[2] = { 0, 0 };
    float    pp[2] = { 0.0f, 0.0f };
    for(k = kmin; k <= kmax; k++) {
        float p = s_pow[k];
        if(p < thr || p < s_pow[k - 1U] || p <= s_pow[k + 1U]) continue;
        if(p > pp[0]) {
            if(pk[0] && (k - pk[0]) > 4U) { pk[1] = pk[0]; pp[1] = pp[0]; }
            pk[0] = k; pp[0] = p;
        } else if(p > pp[1] && (k - pk[0]) > 4U) {
            pk[1] = k; pp[1] = p;
        }
    }
    if(pk[0] == 0U || pk[1] == 0U) {
        r->err = ANA_ERR_PEAKS;
        return;
    }
    uint32_t ka_bin = (pk[0] < pk[1]) ? pk[0] : pk[1];
    uint32_t kb_bin = (pk[0] < pk[1]) ? pk[1] : pk[0];

    r->fa_meas = refine_freq((float)ka_bin * DF);
    r->fb_meas = refine_freq((float)kb_bin * DF);
    if(r->fa_meas < FREQ_MIN_HZ || r->fb_meas > FREQ_MAX_HZ || r->fb_meas <= r->fa_meas) {
        r->err = ANA_ERR_RANGE;
        return;
    }

    cpx_t xa1 = phasor(r->fa_meas);
    r->amp_a = cabs_(xa1);
    uint32_t h = (fabsf(r->fb_meas - 3.0f * r->fa_meas) < HARMONIC_TOL_HZ) ? 5U : 3U;
    r->harm_a = cabs_(phasor((float)h * r->fa_meas)) / r->amp_a;
    r->type_a = (r->harm_a > 0.5f / (float)(h * h)) ? WAVE_TRI : WAVE_SINE;

    cpx_t xb1 = csub(phasor(r->fb_meas), a_contribution(r, xa1, r->fb_meas));
    r->amp_b = cabs_(xb1);
    cpx_t xb3 = csub(phasor(3.0f * r->fb_meas), a_contribution(r, xa1, 3.0f * r->fb_meas));
    r->harm_b = cabs_(xb3) / r->amp_b;
    r->type_b = (r->harm_b > 0.5f / 9.0f) ? WAVE_TRI : WAVE_SINE;

    plan_output(r);
    r->err = ANA_OK;
}

const float *dsp_analyze_spectrum(uint32_t *num_bins, float *df_hz)
{
    if(num_bins) *num_bins = N / 2U;
    if(df_hz)    *df_hz    = DF;
    return s_pow;
}
