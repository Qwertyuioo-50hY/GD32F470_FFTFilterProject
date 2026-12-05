#ifndef TJC_UI_H
#define TJC_UI_H

#include <stdint.h>
#include <stdbool.h>
#include "dsp_analyze.h"
#include "wave_gen.h"

#define TJC_LCD_W       800U
#define TJC_LCD_H       480U
#define TJC_WORK_BAUD   115200U

typedef enum {
    UI_ACT_NONE = 0,
    UI_ACT_START,
    UI_ACT_SET_PHASE,
    UI_ACT_DELTA_PHASE,
} ui_action_type_t;

typedef struct {
    ui_action_type_t type;
    int32_t          arg_deg;
} ui_action_t;

typedef enum {
    UI_STATE_IDLE = 0,
    UI_STATE_SAMPLING,
    UI_STATE_DONE,
    UI_STATE_ERROR,
} ui_state_t;

void        tjc_ui_init(uint32_t init_phase_deg);
void        tjc_ui_set_status(ui_state_t st, const char *msg);
void        tjc_ui_update_result(const ana_result_t *res, const wave_info_t *info,
                                 uint32_t phase_deg, uint32_t elapsed_ms);
void        tjc_ui_update_phase(uint32_t phase_deg, bool has_output);
void        tjc_ui_cycle_font(void);
ui_action_t tjc_ui_on_touch(uint16_t x, uint16_t y);

#endif
