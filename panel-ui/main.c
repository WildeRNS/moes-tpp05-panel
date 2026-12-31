/* Solar dashboard for MOES TPP05 (480x854, LVGL 9.2, fbdev + evdev)
 * Layout/logic ported from the user's ESPHome CYD YAML (240x320 -> scaled x2 + reflow).
 */
#include "lvgl.h"
#include "home_logo_icon.h"
#include "assistant.h"
#include "wake/wake_local.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/time.h>
#include <stdarg.h>
#include <pthread.h>
#include <time.h>
#include <sys/stat.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <linux/input.h>
#include <arpa/inet.h>

/* ---- palette (from yaml) ---- */
#define COL_BLACK        0x000000
#define COL_WHITE        0xFFFFFF
#define COL_OFFWHITE     0xF8FAFC
#define COL_GREEN        0x1A9C4B
#define COL_RED          0xE53935
#define COL_YELLOW       0xE08A1E
#define COL_ORANGE       0xFFA800
#define COL_GRAY_LIGHT   0xFAFAFA
#define COL_GRAY_BORDER  0xE0E0E0
#define COL_GRAY_TEXT    0x757575
#define COL_CARD_BG_L    0xE8FCEF
#define COL_CARD_BG_D    0x1A2E22
#define COL_PILL_BG_D    0x222222
#define COL_PILL_BRD_D   0x444444
#define COL_BLUE         0x2196F3

#define FONT_DIR "/tuya/data/ui/fonts/"

/* ---- fonts (tiny_ttf) ---- */
static lv_font_t *f_small, *f_small_mode, *f_small_bold, *f_label, *f_value, *f_value_big, *f_pct, *f_title, *f_icons, *f_icons_small, *f_batt_dir, *f_state, *f_grid_off, *f_mdi;
static bool have_grid_tower_icon = false;

/* ---- widgets ---- */
static lv_obj_t *title_label, *status_label, *lbl_main_warning_icon, *lbl_wifi_icon, *lbl_mic_icon;
static lv_obj_t *lbl_home_cons, *lbl_home_grid_icon, *lbl_light_badge_lbl, *light_badge;
static lv_obj_t *battery_card, *batt_dir_icon, *pct_label, *batt_voltage_lbl, *batt_power_lbl,
                 *battery_bar, *time_info_label;
static lv_obj_t *pill_home, *pill_pv, *pill_batt;
static lv_obj_t *home_arc, *home_icon_lbl, *home_value;
static lv_obj_t *pv_arc, *pv_icon_lbl, *pv_value;
static lv_obj_t *batt_arc, *batt_icon_lbl, *batt_val_card;
static lv_obj_t *graph_title, *pv_day_lbl, *pv_rem_lbl;
static lv_obj_t *y_scale_max, *y_scale_mid, *y_scale_zero;
static lv_obj_t *pv_canvas, *theme_btn, *theme_btn_lbl;
static lv_obj_t *btn_light, *btn_home, *btn_light_icon, *btn_home_icon, *btn_light_lbl, *btn_home_lbl;

static lv_font_t *f_icons_large, *f_icons_huge, *f_ss_clock, *f_ss_date, *f_weather_icon, *f_weather_temp;

/* wifi / btproxy helpers (defined later, used by the web page above them) */
typedef struct { char ssid[64]; char block[768]; } wifi_net_t;
typedef struct {
    int enabled, mdns, avoid_wifi, port;
    char name[40], area[40], enc[80];
} btp_cfg_t;
static int wifi_read_nets(const char * path, wifi_net_t * out, int maxn);
static void btp_cfg_load(btp_cfg_t * c);
static bool btp_running(void);
static bool zb_bridge_up(void);

/* ---- overlay widgets ---- */
static lv_obj_t *battery_overlay, *home_power_overlay, *inverter_overlay;
static lv_obj_t *ss_ov, *ss_clock, *ss_date;   /* screensaver: dimmed bg + big clock + date */
static lv_obj_t *ss_mic_icon;
static int mic_icon_mode = -1;
static int hw_mic_muted(void);
/* voice assistant overlay */
static lv_font_t *f_assist_status, *f_assist_sub;
static lv_obj_t *assist_ov, *assist_halo1, *assist_halo2, *assist_halo3;
static lv_obj_t *assist_ring1, *assist_ring2, *assist_mic, *assist_wave;
static lv_obj_t *assist_status_lbl, *assist_sub_lbl, *assist_cap_lbl;
static lv_obj_t *assist_waveglow1, *assist_waveglow2;
static lv_obj_t *ss_weather_row, *ss_weather_icon, *ss_weather_temp, *ss_weather_cond;
/* weather on the screensaver (entity set via web panel, default weather.home) */
static char w_cond[40] = {0};
static char w_unit[12] = "\u00B0C";
static float w_temp = NAN;
static bool w_valid = false;
static int weather_tick = 0;
static lv_obj_t *bms_back_btn_lbl, *lbl_bms_title;
static lv_obj_t *ov_card_cap, *arc_bms_rem, *lbl_bms_rem, *lbl_bms_ah_unit;
static lv_obj_t *ov_card_p1, *lbl_bms_volts, *lbl_bms_cycles;
static lv_obj_t *ov_card_p2, *lbl_bms_max_cell, *lbl_bms_min_cell;
static lv_obj_t *ov_card_p3, *lbl_bms_avg_cell, *lbl_bms_delta;
static lv_obj_t *ov_card_status, *lbl_bms_prot, *lbl_bms_bal;
static lv_obj_t *ov_card_h_p1, *ov_card_h_volt, *ov_card_h_p2, *ov_card_h_p3;
static lv_obj_t *ov_card_inv_status, *ov_card_inv_warn, *ov_card_inv_pv, *ov_card_inv_gen;
static lv_obj_t *ov_card_inv_priority, *lbl_inv_out_icon, *lbl_inv_out_val, *lbl_inv_chg_icon, *lbl_inv_chg_val;
static lv_obj_t *ov_card_inv_temps, *lbl_inv_temp_inv, *lbl_inv_temp_pv, *lbl_inv_temp_dcdc;
static lv_obj_t *home_back_btn_lbl, *lbl_home_title;
static lv_obj_t *arc_gr2pw, *lbl_gr2pw_icon, *lbl_gr2pw_val, *lbl_gr2pw_unavail;
static lv_obj_t *arc_inv220, *lbl_inv220_icon, *lbl_inv220_val, *lbl_inv220_unavail;
static lv_obj_t *arc_gr2pw_volt, *lbl_gr2pw_volt, *arc_1din_volt, *lbl_1din_volt;
static lv_obj_t *lbl_daily_en, *lbl_daily_en_val, *lbl_monthly_en, *lbl_monthly_en_val;
static lv_obj_t *lbl_forecast_title, *lbl_forecast_today_lbl, *lbl_forecast_today_val,
                 *lbl_forecast_sep, *lbl_forecast_tomorrow_lbl, *lbl_forecast_tomorrow_val,
                 *lbl_forecast_row2, *lbl_forecast_row2_val;
static lv_obj_t *inverter_back_btn_lbl, *lbl_inverter_title;
static lv_obj_t *lbl_inv_site_mode, *lbl_inv_power_flow;
static lv_obj_t *lbl_inv_warning_icon, *lbl_inv_alarm_context, *lbl_inv_warning_details;
static lv_obj_t *lbl_inv_pv1_power, *lbl_inv_pv2_power, *lbl_inv_pv1_voltage, *lbl_inv_pv2_voltage;
static lv_obj_t *lbl_inv_pv_gen_day, *lbl_inv_pv1_gen_day, *lbl_inv_pv2_gen_day;
static lv_timer_t *close_battery_timer, *close_home_timer, *close_inverter_timer;
static lv_obj_t *wifi_overlay, *wifi_back_btn_lbl, *lbl_wifi_title, *lbl_wifi_ssid, *lbl_wifi_state,
                 *lbl_wifi_ip, *lbl_wifi_gw, *lbl_wifi_sig, *lbl_wifi_link, *lbl_wifi_mac;
static lv_timer_t *close_wifi_timer;
static int wifi_up = -1;
static lv_obj_t *light_overlay, *house_overlay, *home_lights_overlay, *curtain_overlay;
static lv_obj_t *lightov_back_btn_lbl, *lbl_lightov_title;
static lv_obj_t *curtain_back_btn_lbl;
static lv_timer_t *close_light_timer, *close_house_timer, *close_home_lights_timer, *close_curtain_timer;

/* ---- Сторінка «Світло» (розширена) ---- */
#define LP_N_LIGHTS 21
#define CURTAIN_ENTITY "cover.main_room_curtain"
static const char * const lp_entity[LP_N_LIGHTS] = {
    "light.corridor",
    "light.corridor_foot_light",
    "light.outdoor",
    "light.garage",
    "light.saray_switch_1",
    "light.saray_switch_2",
    "light.kukhnia_osnovne",
    "light.kitchen_cell_group",
    "light.kitchen_work_zone_light",
    "light.main_light_switch",
    "light.garderobna",
    "light.bedroom_top_light",
    "light.bedroom_table_lamp",
    "light.light_under_bed",
    "light.sonoff_1000e185eb",
    "light.sonoff_1000e16600",
    "light.office_light",
    "light.serverna_top_light",
    "light.serverna_led",
    "light.bathroom_main_light",
    "light.bathroom_mirror_lights",
};
static const char * const lp_name_key[LP_N_LIGHTS] = {
    "light_corridor_name",
    "light_corridor_foot_name",
    "light_outdoor_name",
    "light_garage_name",
    "light_saray_1_name",
    "light_saray_2_name",
    "light_kukhnia_name",
    "light_cell_name",
    "light_work_zone_name",
    "light_main_living_name",
    "light_garderobna_name",
    "light_bedroom_top_name",
    "light_bedroom_table_name",
    "light_bed_name",
    "light_bed_left_name",
    "light_bed_right_name",
    "light_office_name",
    "light_serverna_top_name",
    "light_serverna_led_name",
    "light_bathroom_main_name",
    "light_bathroom_mirror_name",
};
static const char * const lp_pretty[LP_N_LIGHTS] = {
    "Коридор",
    "Підсвітка коридору",
    "Вуличне світло",
    "Гараж",
    "Сарай 1",
    "Сарай 2",
    "Кухня — основне",
    "Кухня — додаткове",
    "Робоча зона",
    "Верхнє світло у вітальні",
    "Гардеробна",
    "Верхній світильник",
    "Настільна лампа",
    "Ліжко",
    "Лівий",
    "Правий",
    "Верхні споти",
    "Серверна (верх)",
    "LED-стрічка",
    "Верхнє світло",
    "Дзеркало",
};
/* indices with brightness slider: 0 corridor, 6 kukhnia_osnovne, 7 kitchen_cell_group, 16 office_light */
static const bool lp_dim[LP_N_LIGHTS] = {true, false, false, false, false, false, true, true, false, false, false, false, false, false, false, false, true, false, false, false, false};
static int lp_on[LP_N_LIGHTS];          /* -1 unknown, 0/1 */
static int lp_pct[LP_N_LIGHTS];         /* 0..100 */
static int lp_pend_on[LP_N_LIGHTS];     /* -1 none */
static int lp_pend_pct[LP_N_LIGHTS];    /* -1 none */
static uint32_t lp_pend_until[LP_N_LIGHTS];
static lv_obj_t *lp_card[LP_N_LIGHTS];
static lv_obj_t *lp_icon[LP_N_LIGHTS];
static lv_obj_t *lp_name_lbl[LP_N_LIGHTS];
static lv_obj_t *lp_status[LP_N_LIGHTS];
static lv_obj_t *lp_sw[LP_N_LIGHTS];
static lv_obj_t *lp_pct_lbl[LP_N_LIGHTS];
static lv_obj_t *lp_slider[LP_N_LIGHTS];
static lv_obj_t *lp_sensor_temp_lbl = NULL, *lp_sensor_hum_lbl = NULL;
static lv_obj_t *lp_scroll = NULL;
static bool lp_drag_guard = false;
static lv_coord_t lp_press_y = 0;
static float lp_temp = NAN, lp_hum = NAN;
static uint32_t lp_last_toggle_ms = 0;

/* ---- Home page ("Дім") ---- */
#define HOUSE_N_LIGHTS 12
static int  h_conn_ok = -1;
static char h_ha_ver[32] = "", h_ha_upd[16] = "";
static int  h_ha_update_on = 0;
static int  h_lights_on[HOUSE_N_LIGHTS];
static int  h_lights_pend[HOUSE_N_LIGHTS];
static uint32_t h_lights_pend_until[HOUSE_N_LIGHTS];
static int  h_tv_on = -1, h_tv_pend = -1;
static uint32_t h_tv_pend_until = 0;
static float h_clim_cur = NAN, h_clim_target = NAN;
static int  h_clim_mode = -1;          /* 0 heat, 1 cool, 2 off */

/* boiler: 0 eco, 1 off, 2 performance, 3 electric */
static int  h_boiler_mode = -1, h_boiler_pend_mode = -1;
static int  h_boiler_heating = -1;   /* 1 on, 0 off, -1 unknown */
static uint32_t h_boiler_pend_mode_until = 0;
static float h_boiler_target = NAN, h_boiler_pend_target = NAN;
static uint32_t h_boiler_pend_target_until = 0;
static char h_boiler_warm[32] = "", h_boiler_time[32] = "";
static const char * const h_boiler_mode_key[4] = {"eco", "off", "performance", "electric"};
static const char * const h_boiler_mode_name[4] = {"Еко", "Вимк.", "Буст", "Нагрівання"};
static int  h_clim_pend_mode = -1; static uint32_t h_clim_pend_mode_until = 0;
static float h_clim_pend_target = NAN; static uint32_t h_clim_pend_target_until = 0;
static char h_clim_action[24] = "";
static float h_en_today = NAN;
static float h_en_hourly[24];
static bool  h_en_hist_valid = false;
static char  h_w_cond[32] = "", h_w_unit[12] = "\u00B0C";
static float h_w_temp = NAN, h_w_low = NAN;
static bool  h_w_valid = false;
typedef struct { char cond[32]; float temp; char date[24]; } house_fc_t;
static house_fc_t h_fc[3];
static int h_fc_n = 0;

static lv_obj_t *h_conn_lbl, *h_wifi_icon, *h_wifi_lbl, *h_haver_lbl, *h_update_icon, *h_time_lbl, *h_date_lbl;
static lv_obj_t *h_weather_icon, *h_weather_temp, *h_weather_cond, *h_fc_title, *h_fc_day[3], *h_fc_icon[3], *h_fc_temp[3];
typedef struct {
    lv_obj_t * glass;
    lv_obj_t * left, * right;
    lv_obj_t * tie[2];
    lv_obj_t * sun;
    lv_obj_t * sun_ray[4];
    lv_obj_t * cloud[6];
    lv_obj_t * moon;
    lv_obj_t * moon_spot[2];
    lv_obj_t * star[8];
    int span_w, panel_h;
    int panel_left, panel_top;
} curtain_scene_t;
static curtain_scene_t curtain_scene;
static lv_obj_t *h_card_curtain, *h_curtain_status;
static lv_obj_t *curtain_title_lbl;
static lv_obj_t *curtain_open_icon, *curtain_close_icon;
static char curtain_state[24] = "—";
static int curtain_pos = -1;
static int curtain_preview_pos = -1;
static bool curtain_force_night = false;
static lv_obj_t *h_card_tv, *h_tv_icon, *h_tv_status, *h_tv_sw;
static lv_obj_t *h_card_clim, *h_clim_cur_lbl, *h_clim_target_lbl, *h_clim_btn_minus, *h_clim_btn_plus;
static lv_obj_t *h_clim_icon, *h_clim_rad_lbl, *h_clim_mode_btn[3], *h_clim_mode_lbl[3];
static lv_obj_t *h_card_boiler, *h_boiler_state_lbl, *h_boiler_target_lbl,
                 *h_boiler_icon, *h_boiler_mode_btn[4], *h_boiler_mode_lbl[4],
                 *h_boiler_btn_minus, *h_boiler_btn_plus,
                 *h_boiler_scale_fill, *h_boiler_scale_marker,
                 *h_boiler_warm_lbl, *h_boiler_warm_val, *h_boiler_time_val;
static lv_obj_t *h_card_energy, *h_en_max_lbl, *h_en_mid_lbl, *h_en_zero_lbl;
static lv_obj_t *h_en_grid[3], *h_en_bar[24], *h_en_x_lbl[5];
static lv_obj_t *h_lights_card[HOUSE_N_LIGHTS], *h_lights_icon[HOUSE_N_LIGHTS], *h_lights_name[HOUSE_N_LIGHTS];
static lv_obj_t *h_lights_status[HOUSE_N_LIGHTS], *h_lights_sw[HOUSE_N_LIGHTS];
static lv_obj_t *home_lights_back_lbl, *lbl_home_lights_title;
static lv_obj_t *h_home_cards[40];
static int h_home_ncards = 0;
static void h_home_card(lv_obj_t * o) { if(o && h_home_ncards < 40) h_home_cards[h_home_ncards++] = o; }
static bool h_ui_busy = false;

static bool is_dark = true;
static bool time_known = false;          /* system clock set from a real Date header */
#define THEME_STATE_FILE "/tuya/data/ui/theme_state"
#define BG_BIN_FILE      "/tuya/data/ui/bg.bin"
#define UI_W 480
#define UI_H 854
static lv_image_dsc_t bg_dsc;
static lv_image_dsc_t home_logo_dsc;
static uint8_t *bg_buf = NULL;
static bool bg_loaded = false;

#define CANVAS_W 384
#define CANVAS_H 224
static uint8_t canvas_buf[CANVAS_W * CANVAS_H * 4];

/* ---- data model (filled by HA client later) ---- */
typedef struct {
    float battery_pct, pv_power, home_power, battery_power;
    float batt_voltage;
    float bms_full_cap, bms_rem_cap, bms_cycles, bms_avg_cell, bms_delta, bms_max_cell, bms_min_cell;
    float pv_day, pv_rem, daily_energy, monthly_energy;
    float gr2pw_power, inv220_power, gr2pw_volt, din_volt;
    float forecast_today, forecast_tomorrow, forecast_total;
    float inv_pv1_power, inv_pv2_power, inv_pv1_voltage, inv_pv2_voltage;
    float inv_pv_gen_day, inv_pv1_gen_day, inv_pv2_gen_day;
    float inv_temp_inverter, inv_temp_pv, inv_temp_dcdc;
    char inv_output_priority[64], inv_charge_priority[64];
    char inv_priority[64], inv_site_mode[64], inv_system_status[64];
    char inv_power_flow[96], inv_alarm_context[96], inv_warning_details[96];
    char batt_status[32], batt_time_readable[48], batt_completion_date[48];
    char bms_protections[96], bms_balancers[96];
    char pv_history[1024];
    int grid_off;
} app_state_t;

static app_state_t st;

static float pv_history[56];
static int pv_count = 0;

static void state_reset_nan(void)
{
    memset(&st, 0, sizeof(st));
    float *vals[] = {
        &st.battery_pct, &st.pv_power, &st.home_power, &st.battery_power, &st.batt_voltage,
        &st.bms_full_cap, &st.bms_rem_cap, &st.bms_cycles, &st.bms_avg_cell, &st.bms_delta,
        &st.bms_max_cell, &st.bms_min_cell, &st.pv_day, &st.pv_rem, &st.daily_energy,
        &st.monthly_energy, &st.gr2pw_power, &st.inv220_power, &st.gr2pw_volt, &st.din_volt,
        &st.forecast_today, &st.forecast_tomorrow, &st.forecast_total,
        &st.inv_pv1_power, &st.inv_pv2_power, &st.inv_pv1_voltage, &st.inv_pv2_voltage,
        &st.inv_pv_gen_day, &st.inv_pv1_gen_day, &st.inv_pv2_gen_day,
        &st.inv_temp_inverter, &st.inv_temp_pv, &st.inv_temp_dcdc
    };
    for (size_t i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) *vals[i] = NAN;
}


static void ui_update_values(void);
static void update_pv_chart(void);
static bool overlay_visible(lv_obj_t * ov);
static void ha_refresh_bms(void);
static void ha_refresh_home(void);
static void ha_refresh_inv(void);
static void ui_update_bms(void);
static void ui_update_home(void);
static void ui_update_inverter(void);
static void ha_refresh_light(void);
static void ha_refresh_curtain(void);
static void ui_update_curtain(void);
static void ui_update_light(void);
static void weather_refresh(void);
static void ui_update_weather(void);
static void kyiv_hm(int * hh, int * mm);
static void house_refresh_states(void);
static void house_refresh_weather(void);
static void house_refresh_history(void);
static void house_refresh_all(void);
static void ui_update_house(void);
static void ui_update_house_weather(void);
static void ui_update_house_energy(void);
static void ui_update_house_lights(void);
static void ui_update_house_clock(void);
static void house_apply_theme(bool dark);
static void build_house_pages(lv_obj_t * scr);
static void build_overlays(lv_obj_t * scr);
static void open_overlay(lv_obj_t * ov, lv_timer_t * t);
static void build_assistant_overlay(void);
static void assist_ui_timer_cb(lv_timer_t * t);
static void theme_check_time(void);
static void theme_write_state(void);
static void ents_load(void);

/* ================= HA REST client (minimal HTTP/1.1) ================= */
#define UI_CONFIG    "/tuya/data/ui/config.ini"

static char ha_host[64] = {0};
static int  ha_port = 8123;
static char ha_token[512] = {0};
static char wake_host[64] = "192.168.10.51";
static int  wake_port = 10710;
static bool ha_enabled = false;
static int  ha_fail = 0;
static lv_timer_t * ha_timer = NULL;

static volatile int ents_dirty = 0;
static volatile int settings_dirty = 0;
static volatile int web_wake_req = 0;
static volatile int web_theme_toggle_req = 0;
static volatile int web_theme_mode_dirty = 0;
static int theme_mode = 0;   /* 0 auto, 1 light, 2 dark */

void assistant_on_wake(void) { web_wake_req = 1; }

/* ================= voice assistant overlay ================= */

static pthread_mutex_t assist_ui_mu = PTHREAD_MUTEX_INITIALIZER;
static volatile int assist_ui_state = ASSIST_UI_IDLE;
static char assist_ui_heard_s[300] = "";
static char assist_ui_answer_s[500] = "";
static float assist_wave_t = 0.0f;
static float assist_mic_t = 0.0f;
static float assist_ring_t = 0.0f;
static int assist_ui_last_state = -1;
static int assist_ui_last_alpha = 255;
static int assist_ui_last_anim = -1;
static uint32_t assist_ui_hide_at = 0;
static int assist_ui_alpha = 255;
static char assist_ui_last_status[64] = "";
static char assist_ui_last_sub[600] = "";

void assistant_ui_set_state(int state)
{
    if(state == ASSIST_UI_LISTENING) {
        pthread_mutex_lock(&assist_ui_mu);
        assist_ui_heard_s[0] = 0;
        assist_ui_answer_s[0] = 0;
        pthread_mutex_unlock(&assist_ui_mu);
    }
    assist_ui_state = state;
}

void assistant_ui_set_heard(const char *text)
{
    if(!text) return;
    pthread_mutex_lock(&assist_ui_mu);
    snprintf(assist_ui_heard_s, sizeof assist_ui_heard_s, "%s", text);
    pthread_mutex_unlock(&assist_ui_mu);
}

void assistant_ui_set_answer(const char *text)
{
    if(!text) return;
    pthread_mutex_lock(&assist_ui_mu);
    snprintf(assist_ui_answer_s, sizeof assist_ui_answer_s, "%s", text);
    pthread_mutex_unlock(&assist_ui_mu);
}

static lv_obj_t * assist_circle(lv_obj_t * parent, int size, uint32_t color, lv_opa_t opa)
{
    lv_obj_t * c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, size, size);
    lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(c, opa, 0);
    lv_obj_set_pos(c, 240 - size / 2, 238 - size / 2);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
    return c;
}

static void assist_draw_line(lv_layer_t * layer, int x1, int y1, int x2, int y2,
                             int width, lv_color_t color, lv_opa_t opa)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = color;
    d.width = width;
    d.opa = opa;
    d.round_start = true;
    d.round_end = true;
    d.p1.x = x1; d.p1.y = y1;
    d.p2.x = x2; d.p2.y = y2;
    lv_draw_line(layer, &d);
}

static void assist_mic_draw_cb(lv_event_t * e)
{
    lv_layer_t * layer = lv_event_get_layer(e);
    if(!layer) return;
    lv_area_t a;
    lv_obj_get_coords(assist_mic, &a);
    int ox = a.x1, oy = a.y1;
    int cx = ox + 90;

    /* bottom holder arc (U shape) as a polyline */
    int px = 0, py = 0, first = 1;
    for(int k = 0; k <= 16; k++) {
        float th = (150.0f - 120.0f * (float)k / 16.0f) * 3.14159265f / 180.0f;
        int x = cx + (int)lroundf(48.0f * cosf(th));
        int y = oy + 80 + (int)lroundf(48.0f * sinf(th));
        if(!first) assist_draw_line(layer, px, py, x, y, 13, lv_color_hex(0x22D3EE), 28);
        px = x; py = y; first = 0;
    }
    /* soft glow behind the stem/base */
    assist_draw_line(layer, cx, oy + 126, cx, oy + 170, 13, lv_color_hex(0x22D3EE), 26);
    assist_draw_line(layer, cx - 29, oy + 170, cx + 29, oy + 170, 13, lv_color_hex(0x22D3EE), 26);

    /* capsule body */
    lv_draw_rect_dsc_t rd;
    lv_draw_rect_dsc_init(&rd);
    rd.bg_color = lv_color_hex(0x22D3EE);
    rd.bg_opa = 38;
    rd.border_color = lv_color_hex(0xBAF3FF);
    rd.border_width = 5;
    rd.border_opa = 245;
    rd.radius = 22;
    lv_area_t body = { ox + 68, oy + 20, ox + 112, oy + 104 };
    lv_draw_rect(layer, &rd, &body);

    /* holder arc */
    px = 0; py = 0; first = 1;
    for(int k = 0; k <= 16; k++) {
        float th = (150.0f - 120.0f * (float)k / 16.0f) * 3.14159265f / 180.0f;
        int x = cx + (int)lroundf(48.0f * cosf(th));
        int y = oy + 80 + (int)lroundf(48.0f * sinf(th));
        if(!first) assist_draw_line(layer, px, py, x, y, 5, lv_color_hex(0x9FEAFF), 240);
        px = x; py = y; first = 0;
    }
    assist_draw_line(layer, cx, oy + 126, cx, oy + 170, 5, lv_color_hex(0x9FEAFF), 240);
    assist_draw_line(layer, cx - 29, oy + 170, cx + 29, oy + 170, 5, lv_color_hex(0x9FEAFF), 240);
}

#define ASSIST_W_ROWS 6
#define ASSIST_W_COLS 48

static lv_color_t assist_wave_color(float u, float glow)
{
    static const float stops[5] = { 0.0f, 0.26f, 0.50f, 0.74f, 1.0f };
    static const uint32_t hexes[5] = { 0x22D3EE, 0x3B82F6, 0x6366F1, 0xA855F7, 0xF472B6 };
    int k = 0;
    while(k < 3 && u > stops[k + 1]) k++;
    float span = stops[k + 1] - stops[k];
    float f = span > 0.0001f ? (u - stops[k]) / span : 0.0f;
    uint32_t a = hexes[k], b = hexes[k + 1];
    int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    int br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
    int r = ar + (int)lroundf((br - ar) * f);
    int g = ag + (int)lroundf((bg - ag) * f);
    int bl = ab + (int)lroundf((bb - ab) * f);
    lv_color_t c = lv_color_make((uint8_t)r, (uint8_t)g, (uint8_t)bl);
    return lv_color_mix(lv_color_hex(0xEAF8FF), c, (uint8_t)(glow * 125.0f));
}

static void assist_wave_draw_cb(lv_event_t * e)
{
    lv_layer_t * layer = lv_event_get_layer(e);
    if(!layer) return;
    lv_area_t a;
    lv_obj_get_coords(assist_wave, &a);
    int w = a.x2 - a.x1 + 1;
    float xs[ASSIST_W_COLS + 1];
    float ys[ASSIST_W_ROWS][ASSIST_W_COLS + 1];
    lv_color_t cols[ASSIST_W_COLS + 1];
    float glows[ASSIST_W_COLS + 1];
    float envs[ASSIST_W_COLS + 1];

    for(int j = 0; j <= ASSIST_W_COLS; j++) {
        float u = (float)j / (float)ASSIST_W_COLS;
        xs[j] = (float)(a.x1 + (int)(u * (float)(w - 1)));
        envs[j] = sinf(u * 3.14159265f);
        if(envs[j] < 0.0f) envs[j] = 0.0f;
        envs[j] = powf(envs[j], 0.75f);
        float d = (u - 0.5f) / 0.20f;
        glows[j] = expf(-d * d);
        cols[j] = assist_wave_color(u, glows[j]);
    }

    float t = assist_wave_t;
    for(int i = 0; i < ASSIST_W_ROWS; i++) {
        float base = (float)(a.y1 + 58 + i * 27);
        float amp = 24.0f + (float)i * 3.0f;
        for(int j = 0; j <= ASSIST_W_COLS; j++) {
            float u = (float)j / (float)ASSIST_W_COLS;
            float wob = sinf(2.0f * 3.14159265f * 1.20f * u - t * 1.55f + (float)i * 0.55f) * 0.72f
                      + sinf(2.0f * 3.14159265f * 2.75f * u + t * 1.05f - (float)i * 0.42f) * 0.28f;
            ys[i][j] = base + amp * envs[j] * wob;
        }
    }

    /* subtle vertical connectors between the ribbon layers */
    for(int j = 3; j < ASSIST_W_COLS; j += 4) {
        for(int i = 0; i < ASSIST_W_ROWS - 1; i++) {
            int opa = 34 + i * 9 + (int)(glows[j] * 28.0f);
            if(opa > 150) opa = 150;
            assist_draw_line(layer, (int)xs[j], (int)ys[i][j], (int)xs[j], (int)ys[i + 1][j],
                             1, cols[j], (lv_opa_t)opa);
        }
    }
    /* ribbon lines, back to front */
    for(int i = 0; i < ASSIST_W_ROWS; i++) {
        int width = (i == ASSIST_W_ROWS - 1) ? 3 : 2;
        for(int j = 0; j < ASSIST_W_COLS; j++) {
            int opa = 58 + i * 28 + (int)(glows[j] * 48.0f);
            if(opa > 245) opa = 245;
            assist_draw_line(layer, (int)xs[j], (int)ys[i][j], (int)xs[j + 1], (int)ys[i][j + 1],
                             width, cols[j], (lv_opa_t)opa);
        }
    }
}

static void assist_ring_place(lv_obj_t * r, float p, int base_size, int grow, int max_opa)
{
    if(!r) return;
    int s = base_size + (int)((float)grow * p);
    lv_obj_set_size(r, s, s);
    lv_obj_set_pos(r, 240 - s / 2, 238 - s / 2);
    int opa = (int)((float)max_opa * (1.0f - p) * (1.0f - p));
    lv_obj_set_style_border_opa(r, (lv_opa_t)opa, 0);
}

static void build_assistant_overlay(void)
{
    assist_ov = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(assist_ov);
    lv_obj_set_pos(assist_ov, 0, 0);
    lv_obj_set_size(assist_ov, UI_W, UI_H);
    lv_obj_set_style_bg_color(assist_ov, lv_color_hex(0x040A17), 0);
    lv_obj_set_style_bg_opa(assist_ov, LV_OPA_COVER, 0);
    if(bg_loaded) {
        lv_obj_set_style_bg_image_src(assist_ov, &bg_dsc, 0);
        lv_obj_set_style_bg_image_opa(assist_ov, 75, 0);   /* dimmed main-screen background under the assistant */
    }
    lv_obj_remove_flag(assist_ov, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(assist_ov, LV_OBJ_FLAG_CLICKABLE);

    assist_cap_lbl = lv_label_create(assist_ov);
    lv_obj_set_style_text_font(assist_cap_lbl, f_state, 0);
    lv_obj_set_style_text_color(assist_cap_lbl, lv_color_hex(0x5F8FB8), 0);
    lv_obj_set_style_text_letter_space(assist_cap_lbl, 3, 0);
    lv_label_set_text(assist_cap_lbl, "ГОЛОСОВИЙ АСИСТЕНТ");
    lv_obj_align(assist_cap_lbl, LV_ALIGN_TOP_MID, 0, 46);

    assist_halo1 = assist_circle(assist_ov, 340, 0x0A3A6E, 75);
    assist_halo2 = assist_circle(assist_ov, 250, 0x0C4A8A, 85);
    assist_halo3 = assist_circle(assist_ov, 170, 0x0B6BA8, 80);

    assist_ring1 = lv_obj_create(assist_ov);
    lv_obj_remove_style_all(assist_ring1);
    lv_obj_set_style_radius(assist_ring1, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(assist_ring1, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(assist_ring1, 2, 0);
    lv_obj_set_style_border_color(assist_ring1, lv_color_hex(0x67E8F9), 0);
    lv_obj_set_style_border_opa(assist_ring1, 0, 0);
    lv_obj_remove_flag(assist_ring1, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(assist_ring1, LV_OBJ_FLAG_CLICKABLE);
    assist_ring2 = lv_obj_create(assist_ov);
    lv_obj_remove_style_all(assist_ring2);
    lv_obj_set_style_radius(assist_ring2, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(assist_ring2, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(assist_ring2, 2, 0);
    lv_obj_set_style_border_color(assist_ring2, lv_color_hex(0x67E8F9), 0);
    lv_obj_set_style_border_opa(assist_ring2, 0, 0);
    lv_obj_remove_flag(assist_ring2, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(assist_ring2, LV_OBJ_FLAG_CLICKABLE);

    assist_mic = lv_obj_create(assist_ov);
    lv_obj_remove_style_all(assist_mic);
    lv_obj_set_pos(assist_mic, 150, 133);
    lv_obj_set_size(assist_mic, 180, 210);
    lv_obj_remove_flag(assist_mic, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(assist_mic, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(assist_mic, assist_mic_draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);

    assist_status_lbl = lv_label_create(assist_ov);
    lv_obj_set_style_text_font(assist_status_lbl, f_assist_status ? f_assist_status : f_title, 0);
    lv_obj_set_style_text_color(assist_status_lbl, lv_color_hex(0xEAF8FF), 0);
    lv_obj_align(assist_status_lbl, LV_ALIGN_TOP_MID, 0, 386);
    lv_label_set_text(assist_status_lbl, "");

    assist_sub_lbl = lv_label_create(assist_ov);
    lv_obj_set_style_text_font(assist_sub_lbl, f_assist_sub ? f_assist_sub : f_small, 0);
    lv_obj_set_style_text_color(assist_sub_lbl, lv_color_hex(0xA7D4EE), 0);
    lv_obj_set_style_text_align(assist_sub_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(assist_sub_lbl, 424);
    lv_obj_set_height(assist_sub_lbl, 92);
    lv_label_set_long_mode(assist_sub_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(assist_sub_lbl, 28, 448);
    lv_label_set_text(assist_sub_lbl, "");

    assist_waveglow1 = lv_obj_create(assist_ov);
    lv_obj_remove_style_all(assist_waveglow1);
    lv_obj_set_size(assist_waveglow1, 380, 132);
    lv_obj_set_style_radius(assist_waveglow1, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(assist_waveglow1, lv_color_hex(0x0B4C86), 0);
    lv_obj_set_style_bg_opa(assist_waveglow1, 55, 0);
    lv_obj_set_pos(assist_waveglow1, 50, 664);
    lv_obj_remove_flag(assist_waveglow1, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(assist_waveglow1, LV_OBJ_FLAG_CLICKABLE);
    assist_waveglow2 = lv_obj_create(assist_ov);
    lv_obj_remove_style_all(assist_waveglow2);
    lv_obj_set_size(assist_waveglow2, 230, 76);
    lv_obj_set_style_radius(assist_waveglow2, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(assist_waveglow2, lv_color_hex(0x0E7490), 0);
    lv_obj_set_style_bg_opa(assist_waveglow2, 55, 0);
    lv_obj_set_pos(assist_waveglow2, 125, 692);
    lv_obj_remove_flag(assist_waveglow2, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(assist_waveglow2, LV_OBJ_FLAG_CLICKABLE);

    assist_wave = lv_obj_create(assist_ov);
    lv_obj_remove_style_all(assist_wave);
    lv_obj_set_pos(assist_wave, 0, 554);
    lv_obj_set_size(assist_wave, UI_W, 300);
    lv_obj_remove_flag(assist_wave, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(assist_wave, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(assist_wave, assist_wave_draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);

    lv_obj_add_flag(assist_ov, LV_OBJ_FLAG_HIDDEN);
}

static void assist_ui_timer_cb(lv_timer_t * t)
{
    (void)t;
    if(!assist_ov) return;
    int st = assist_ui_state;
    if(st != assist_ui_last_state) {
        assist_ui_last_state = st;
        if(st == ASSIST_UI_IDLE) {
            if(overlay_visible(assist_ov)) assist_ui_hide_at = lv_tick_get() + 650;
        } else {
            assist_ui_hide_at = (st == ASSIST_UI_ERROR) ? lv_tick_get() + 2600 : 0;
            if(!overlay_visible(assist_ov)) {
                lv_obj_remove_flag(assist_ov, LV_OBJ_FLAG_HIDDEN);
                lv_obj_move_foreground(assist_ov);
                assist_ui_alpha = 0;
                assist_wave_t = 0.0f;
                assist_mic_t = 0.0f;
                assist_ring_t = 0.0f;
                assist_ui_last_anim = -1;
                assist_ui_last_status[0] = 0;
                assist_ui_last_sub[0] = 0;
                lv_obj_set_style_opa(assist_ov, (lv_opa_t)0, 0);
                assist_ui_last_alpha = -1;
            }
            web_wake_req = 1;
        }
    }
    if(!overlay_visible(assist_ov)) return;

    char heard[300], answer[500];
    pthread_mutex_lock(&assist_ui_mu);
    snprintf(heard, sizeof heard, "%s", assist_ui_heard_s);
    snprintf(answer, sizeof answer, "%s", assist_ui_answer_s);
    pthread_mutex_unlock(&assist_ui_mu);

    const char * status = "";
    const char * sub = "";
    switch(st) {
        case ASSIST_UI_LISTENING: status = "Слухаю…"; sub = heard[0] ? heard : "Говори…"; break;
        case ASSIST_UI_THINKING:  status = "Розпізнаю…"; sub = heard[0] ? heard : "Хвилинку…"; break;
        case ASSIST_UI_SPEAKING:  status = "Відповідаю…"; sub = answer[0] ? answer : heard; break;
        case ASSIST_UI_ERROR:     status = "Не вийшло"; sub = heard[0] ? heard : "Не почув, спробуй ще"; break;
        default: break;
    }
    if(strcmp(status, assist_ui_last_status) != 0) {
        snprintf(assist_ui_last_status, sizeof assist_ui_last_status, "%s", status);
        lv_label_set_text(assist_status_lbl, status);
        lv_obj_set_style_text_color(assist_status_lbl,
            lv_color_hex(st == ASSIST_UI_ERROR ? 0xFFC2C2 : 0xEAF8FF), 0);
    }
    if(strcmp(sub, assist_ui_last_sub) != 0) {
        snprintf(assist_ui_last_sub, sizeof assist_ui_last_sub, "%s", sub);
        lv_label_set_text(assist_sub_lbl, sub);
    }

    uint32_t now = lv_tick_get();
    if(assist_ui_hide_at && (int32_t)(now - assist_ui_hide_at) >= 0) {
        assist_ui_alpha -= 52;
        if(assist_ui_alpha <= 0) {
            lv_obj_add_flag(assist_ov, LV_OBJ_FLAG_HIDDEN);
            assist_ui_alpha = 0;
            assist_ui_last_alpha = 0;
            return;
        }
    } else if(assist_ui_alpha < 255) {
        assist_ui_alpha += 52;
        if(assist_ui_alpha > 255) assist_ui_alpha = 255;
    }
    if(assist_ui_alpha != assist_ui_last_alpha) {
        assist_ui_last_alpha = assist_ui_alpha;
        lv_obj_set_style_opa(assist_ov, (lv_opa_t)assist_ui_alpha, 0);
    }

    /* Listening: the microphone animates, waves stay still.
       Thinking/answering: microphone is still, waves animate. */
    bool mic_anim = (st == ASSIST_UI_LISTENING);
    bool wave_anim = (st == ASSIST_UI_THINKING || st == ASSIST_UI_SPEAKING);
    int anim_mode = mic_anim ? 1 : (wave_anim ? 2 : 0);
    if(anim_mode != assist_ui_last_anim) {
        assist_ui_last_anim = anim_mode;
        lv_obj_invalidate(assist_mic);
        lv_obj_invalidate(assist_wave);
    }

    if(mic_anim) {
        assist_mic_t += 0.13f;
        if(assist_mic_t > 2000.0f) assist_mic_t -= 2000.0f;
        assist_ring_t += 0.028f;
        if(assist_ring_t > 1000.0f) assist_ring_t -= 1000.0f;
    }
    if(wave_anim) {
        assist_wave_t += 0.13f;
        if(assist_wave_t > 2000.0f) assist_wave_t -= 2000.0f;
    }

    if(mic_anim) {
        float pulse = sinf(assist_mic_t * 0.9f);
        if(assist_halo1) lv_obj_set_style_bg_opa(assist_halo1, (lv_opa_t)(78 + (int)(pulse * 22.0f)), 0);
        if(assist_halo2) lv_obj_set_style_bg_opa(assist_halo2, (lv_opa_t)(86 + (int)(pulse * 24.0f)), 0);
        if(assist_halo3) lv_obj_set_style_bg_opa(assist_halo3, (lv_opa_t)(82 - (int)(pulse * 20.0f)), 0);
        float p1 = assist_ring_t - floorf(assist_ring_t);
        float p2 = p1 + 0.5f; if(p2 >= 1.0f) p2 -= 1.0f;
        assist_ring_place(assist_ring1, p1, 118, 238, 180);
        assist_ring_place(assist_ring2, p2, 118, 238, 180);
        int bob = (int)lroundf(4.0f * sinf(assist_mic_t * 1.25f));
        lv_obj_set_pos(assist_mic, 150, 133 + bob);
        lv_obj_invalidate(assist_mic);
    } else {
        if(assist_halo1) lv_obj_set_style_bg_opa(assist_halo1, 78, 0);
        if(assist_halo2) lv_obj_set_style_bg_opa(assist_halo2, 86, 0);
        if(assist_halo3) lv_obj_set_style_bg_opa(assist_halo3, 82, 0);
        if(assist_ring1) lv_obj_set_style_border_opa(assist_ring1, 0, 0);
        if(assist_ring2) lv_obj_set_style_border_opa(assist_ring2, 0, 0);
        lv_obj_set_pos(assist_mic, 150, 133);
    }
    if(wave_anim) lv_obj_invalidate(assist_wave);
}

/* ---------- entity map (editable via web panel) ---------- */
#define ENT_FILE "/tuya/data/ui/entities.ini"

typedef struct { const char * key; const char * label; const char * def; char val[96]; } ent_t;
static ent_t ents[] = {
    /* main screen */
    {"battery_pct",      "Батарея — % заряду", "sensor.bms_battery_state_of_charge", ""},
    {"bms_rem_cap",      "BMS — залишкова ємність (А/г)", "sensor.bms_battery_remaining_capacity", ""},
    {"pv_power",         "PV — потужність (Вт)", "sensor.anenji_anj_11kw_48v_wifi_p_pv_power", ""},
    {"home_power",       "Будинок — потужність (Вт)", "sensor.1din_relay_main_power", ""},
    {"battery_power",    "Батарея — потужність (Вт)", "sensor.bms_battery_power", ""},
    {"batt_voltage",     "Батарея — напруга (В)", "sensor.bms_battery_total_voltage", ""},
    {"pv_day",           "PV — генерація за день", "sensor.solar_power_generation_day", ""},
    {"pv_rem",           "PV — залишок прогнозу на сьогодні", "sensor.volcast_solar_forecast_solar_forecast_remaining_today", ""},
    {"pv_history",       "PV — історія за день (input_text)", "input_text.pv_today_history", ""},
    {"inv_priority",     "Інвертор — пріоритет джерела", "sensor.anenji_anj_11kw_48v_wifi_p_output_source_priority", ""},
    {"inv_system_status","Інвертор — системний статус", "sensor.anenji_anj_11kw_48v_wifi_p_system_status", ""},
    {"batt_time",        "Батарея — час заряду/розряду (атрибути)", "sensor.solar_battery_time_remaining", ""},
    /* BMS overlay */
    {"bms_full_cap",     "BMS — повна ємність (А/г)", "sensor.bms_battery_full_capacity", ""},
    {"bms_cycles",       "BMS — цикли", "sensor.bms_battery_charging_cycles", ""},
    {"bms_avg_cell",     "BMS — середня напруга елемента", "sensor.bms_average_cell_voltage", ""},
    {"bms_delta",        "BMS — дельта елементів", "sensor.bms_battery_delta_cell_voltage", ""},
    {"bms_max_cell",     "BMS — макс. елемент", "sensor.bms_max_cell_voltage", ""},
    {"bms_min_cell",     "BMS — мін. елемент", "sensor.bms_min_cell_voltage", ""},
    {"bms_protections",  "BMS — захисти", "sensor.bms_battery_protections", ""},
    {"bms_balancers",    "BMS — балансування", "sensor.bms_active_balancers", ""},
    /* Електрика overlay */
    {"gr2pw_power",      "Електрика — загальний вхід (Вт)", "sensor.vkhid_gr2pw_power", ""},
    {"inv220_power",     "Електрика — вхід в інвертор (Вт)", "sensor.invertor_220_in_power", ""},
    {"gr2pw_volt",       "Електрика — вхідна напруга (В)", "sensor.vkhid_gr2pw_voltage", ""},
    {"din_volt",         "Електрика — напруга в будинку (В)", "sensor.1din_relay_main_voltage", ""},
    {"daily_energy",     "Електрика — спожито за день", "sensor.overal_in_house_daily_energy_total", ""},
    {"monthly_energy",   "Електрика — спожито за місяць", "sensor.overal_in_house_monthly_energy_total", ""},
    {"forecast_today",   "Прогноз споживання — сьогодні", "sensor.house_energy_forecast_today", ""},
    {"forecast_tomorrow","Прогноз споживання — завтра", "sensor.house_energy_forecast_tomorrow", ""},
    {"forecast_total",   "Прогноз споживання на місяць", "sensor.miska_merezha_forecast_total", ""},
    /* Інвертор overlay */
    {"inv_site_mode",    "Інвертор — режим роботи", "sensor.anenji_anj_11kw_48v_wifi_p_site_mode", ""},
    {"inv_power_flow",   "Інвертор — потік потужності", "sensor.anenji_anj_11kw_48v_wifi_p_power_flow", ""},
    {"inv_output_priority", "Інвертор — пріоритет роботи", "sensor.anenji_anj_11kw_48v_wifi_p_output_source_priority", ""},
    {"inv_charge_priority", "Інвертор — пріоритет зарядки", "sensor.anenji_anj_11kw_48v_wifi_p_charge_source_priority", ""},
    {"inv_temp_inverter", "Інвертор — температура інвертора", "sensor.anenji_anj_11kw_48v_wifi_p_inverter_temperature", ""},
    {"inv_temp_pv",      "Інвертор — температура PV", "sensor.anenji_anj_11kw_48v_wifi_p_pv_temperature", ""},
    {"inv_temp_dcdc",    "Інвертор — температура DC-DC", "sensor.anenji_anj_11kw_48v_wifi_p_dcdc_temperature", ""},
    {"inv_alarm_context","Інвертор — контекст тривоги", "sensor.anenji_anj_11kw_48v_wifi_p_alarm_context", ""},
    {"inv_warning_details","Інвертор — деталі попереджень", "sensor.anenji_anj_11kw_48v_wifi_p_warning_details", ""},
    {"inv_pv1_power",    "Інвертор — PV1 потужність", "sensor.anenji_anj_11kw_48v_wifi_p_pv1_power", ""},
    {"inv_pv2_power",    "Інвертор — PV2 потужність", "sensor.anenji_anj_11kw_48v_wifi_p_pv2_power", ""},
    {"inv_pv1_voltage",  "Інвертор — PV1 напруга", "sensor.anenji_anj_11kw_48v_wifi_p_pv1_voltage", ""},
    {"inv_pv2_voltage",  "Інвертор — PV2 напруга", "sensor.anenji_anj_11kw_48v_wifi_p_pv2_voltage", ""},
    {"inv_pv_gen_day",   "Інвертор — всього за день", "sensor.anenji_anj_11kw_48v_wifi_p_pv_generation_day", ""},
    {"inv_pv1_gen_day",  "Інвертор — PV1 за день", "sensor.pv1_produced_energy_daily", ""},
    {"inv_pv2_gen_day",  "Інвертор — PV2 за день", "sensor.pv2_produced_energy_daily", ""},
    {"home_ha_version", "Дім: версія HA — сутність", "sensor.current_version", ""},
    {"home_ha_update", "Дім: оновлення HA — сутність", "binary_sensor.ha_latest_version_update_available", ""},
    {"home_weather", "Дім: погода — сутність", "weather.home", ""},
    {"home_tv", "Дім: ТВ — сутність", "switch.watch_tv", ""},
    {"home_climate", "Дім: клімат — сутність", "climate.living_room_thermostat", ""},
    {"home_consumption", "Дім: споживання — потужність", "sensor.vkhid_gr2pw_power", ""},
    {"home_energy_today", "Дім: енергія за день — сутність", "sensor.overal_in_house_daily_energy_total", ""},
    {"home_climate_label", "Дім: підпис радіатора", "Радіатор", ""},
    {"home_light_1_entity", "Дім: світло 1 — сутність", "light.main_light_switch", ""},
    {"home_light_1_name", "Дім: світло 1 — назва", "Світло у вітальні", ""},
    {"home_light_2_entity", "Дім: світло 2 — сутність", "light.garderobna", ""},
    {"home_light_2_name", "Дім: світло 2 — назва", "Світло у гардеробній", ""},
    {"home_light_3_entity", "Дім: світло 3 — сутність", "light.kukhnia_osnovne", ""},
    {"home_light_3_name", "Дім: світло 3 — назва", "Основне у кухні", ""},
    {"home_light_4_entity", "Дім: світло 4 — сутність", "light.kitchen_cell_group", ""},
    {"home_light_4_name", "Дім: світло 4 — назва", "Додаткове у кухні", ""},
    {"home_light_5_entity", "Дім: світло 5 — сутність", "light.bedroom_top_light", ""},
    {"home_light_5_name", "Дім: світло 5 — назва", "Верхній у спальні", ""},
    {"home_light_6_entity", "Дім: світло 6 — сутність", "light.bedroom_table_lamp", ""},
    {"home_light_6_name", "Дім: світло 6 — назва", "Настільна лампа у спальні", ""},
    {"home_light_7_entity", "Дім: світло 7 — сутність", "light.sonoff_1000e185eb", ""},
    {"home_light_7_name", "Дім: світло 7 — назва", "Світильник лівий, спальня", ""},
    {"home_light_8_entity", "Дім: світло 8 — сутність", "light.sonoff_1000e16600", ""},
    {"home_light_8_name", "Дім: світло 8 — назва", "Світильник правий, спальня", ""},
    {"home_light_9_entity", "Дім: світло 9 — сутність", "light.office_light", ""},
    {"home_light_9_name", "Дім: світло 9 — назва", "Світло в кабінеті", ""},
    {"home_light_10_entity", "Дім: світло 10 — сутність", "light.garage", ""},
    {"home_light_10_name", "Дім: світло 10 — назва", "Навіс (світло)", ""},
    {"home_light_11_entity", "Дім: світло 11 — сутність", "light.saray_switch_1", ""},
    {"home_light_11_name", "Дім: світло 11 — назва", "Сарай, навіс", ""},
    {"home_light_12_entity", "Дім: світло 12 — сутність", "light.saray_switch_2", ""},
    {"home_light_12_name", "Дім: світло 12 — назва", "Сарай, всередині", ""},
    /* Сторінка «Світло»: редаговані назви 21 світила */
    {"light_corridor_name", "Світло: «Коридор» — назва", "Коридор", ""},
    {"light_corridor_foot_name", "Світло: «Підсвітка коридору» — назва", "Підсвітка коридору", ""},
    {"light_outdoor_name", "Світло: «Вуличне світло» — назва", "Вуличне світло", ""},
    {"light_garage_name", "Світло: «Гараж» — назва", "Гараж", ""},
    {"light_saray_1_name", "Світло: «Сарай 1» — назва", "Сарай 1", ""},
    {"light_saray_2_name", "Світло: «Сарай 2» — назва", "Сарай 2", ""},
    {"light_kukhnia_name", "Світло: «Кухня — основне» — назва", "Кухня — основне", ""},
    {"light_cell_name", "Світло: «Кухня — додаткове» — назва", "Кухня — додаткове", ""},
    {"light_work_zone_name", "Світло: «Робоча зона» — назва", "Робоча зона", ""},
    {"light_main_living_name", "Світло: «Верхнє світло у вітальні» — назва", "Верхнє світло у вітальні", ""},
    {"light_garderobna_name", "Світло: «Гардеробна» — назва", "Гардеробна", ""},
    {"light_bedroom_top_name", "Світло: «Верхній світильник» — назва", "Верхній світильник", ""},
    {"light_bedroom_table_name", "Світло: «Настільна лампа» — назва", "Настільна лампа", ""},
    {"light_bed_name", "Світло: «Ліжко» — назва", "Ліжко", ""},
    {"light_bed_left_name", "Світло: «Лівий» — назва", "Лівий", ""},
    {"light_bed_right_name", "Світло: «Правий» — назва", "Правий", ""},
    {"light_office_name", "Світло: «Верхні споти» — назва", "Верхні споти", ""},
    {"light_serverna_top_name", "Світло: «Серверна (верх)» — назва", "Серверна (верх)", ""},
    {"light_serverna_led_name", "Світло: «LED-стрічка» — назва", "LED-стрічка", ""},
    {"light_bathroom_main_name", "Світло: «Верхнє світло» — назва", "Верхнє світло", ""},
    {"light_bathroom_mirror_name", "Світло: «Дзеркало» — назва", "Дзеркало", ""},
    /* Скрінсейвер: сутність погоди (поле у формі «Датчики та екран» біля світча «Погода на скрінсейвері») */
    {"weather_entity",   "Погода на скрінсейвері — сутність", "weather.home", ""},
    {"home_grid",        "Дім: міська мережа — сутність (off → іконка)", "binary_sensor.oblenergo_grid", ""},
    {"home_boiler",      "Дім: бойлер — сутність", "water_heater.boiler", ""},
    {"home_boiler_warm_water", "Дім: бойлер — нагріто води", "sensor.boiler_warm_water_remaining", ""},
    {"home_boiler_time", "Дім: бойлер — залишилось часу", "sensor.boiler_u_vannii_bathroom_boiler_time_remaining", ""},
    {"home_boiler_heating", "Дім: бойлер — статус нагрівання", "binary_sensor.boiler_heating_status", ""},
};
#define ENTS_N (int)(sizeof ents / sizeof ents[0])

static ent_t * ent_find(const char * key)
{
    for(int i = 0; i < ENTS_N; i++) if(strcmp(ents[i].key, key) == 0) return &ents[i];
    return NULL;
}
static const char * ENT(const char * key) { ent_t * e = ent_find(key); return e ? e->val : ""; }
static const char * lp_title(int idx)
{
    if(idx < 0 || idx >= LP_N_LIGHTS) return "";
    const char * s = ENT(lp_name_key[idx]);
    return (s && s[0]) ? s : lp_pretty[idx];
}

static void ents_load(void)
{
    for(int i = 0; i < ENTS_N; i++) snprintf(ents[i].val, sizeof ents[i].val, "%s", ents[i].def);
    FILE * f = fopen(ENT_FILE, "r");
    if(!f) return;
    char line[256];
    while(fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while(n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        if(!n || line[0] == '#') continue;
        char * eq = strchr(line, '=');
        if(!eq) continue;
        *eq = 0;
        ent_t * e = ent_find(line);
        if(!e) continue;
        char * v = eq + 1;
        while(*v == ' ') v++;
        snprintf(e->val, sizeof e->val, "%s", v);
    }
    fclose(f);
}

/* set/replace a single key in entities.ini, keeping all other lines */
static int ents_file_set(const char * key, const char * val)
{
    FILE * in = fopen(ENT_FILE, "r");
    FILE * out = fopen(ENT_FILE ".tmp", "w");
    if(!out) { if(in) fclose(in); return -1; }
    char line[256];
    int done = 0;
    if(in) {
        while(fgets(line, sizeof line, in)) {
            char * eq = strchr(line, '=');
            if(eq) {
                *eq = 0;
                if(strcmp(line, key) == 0) {
                    if(val && val[0]) fprintf(out, "%s=%s\n", key, val);
                    done = 1;
                    continue;
                }
                *eq = '=';
            }
            fputs(line, out);
        }
        fclose(in);
    }
    if(!done && val && val[0]) fprintf(out, "%s=%s\n", key, val);
    fclose(out);
    chmod(ENT_FILE ".tmp", 0600);
    if(rename(ENT_FILE ".tmp", ENT_FILE) != 0) { remove(ENT_FILE ".tmp"); return -1; }
    return 1;
}

static bool ha_fetch_state(const char * entity, char * out, size_t n);
static void apply_theme(void);
static bool ha_fetch_key(const char * key, char * out, size_t n)
{
    const char * e = ENT(key);
    if(!e || !e[0]) return false;
    return ha_fetch_state(e, out, n);
}

/* ---------- settings (web-editable, settings.ini) ---------- */
#define SETTINGS_FILE "/tuya/data/ui/settings.ini"
enum { S_AUTO_BRIGHT, S_BRIGHT_MIN, S_BRIGHT_MAX, S_PRES_ON, S_PRES_ACTION, S_PRES_DIM,
       S_PRES_TIMEOUT, S_PRES_DIST, S_LUX_THEME, S_LUX_THRESH, S_LUX_BRIGHT_MAX, S_BG_OPA_DARK, S_BG_OPA_LIGHT,
       S_CARD_OPA_DARK, S_CARD_OPA_LIGHT,
       S_SCREENSAVER, S_SS_LUX, S_SS_LUX_MIN, S_SS_LUX_MAX, S_SS_BRIGHT_MIN, S_SS_BRIGHT_MAX, S_WEATHER, S_ASSIST_ON, S_MIC_ON, S_ASSIST_START, S_ASSIST_END,
       S_WAKE_THRESH, S_MIC_GAIN, S_VOLUME, S_OVERLAY_RETURN_SEC, S_OVERLAY_HOLD_DIST, S_COUNT };

typedef struct { const char * key; const char * label; const char * hint; int def, val, min, max, kind; } setting_t;
static setting_t settings[S_COUNT] = {
    {"auto_brightness",   "Автояскравість", "яскравість екрана за датчиком світла",             1, 1, 0, 1, 0},
    {"bright_min",        "Мінімальна яскравість", "0–255",                                     30, 30, 5, 255, 1},
    {"bright_max",        "Максимальна яскравість", "0–255",                                   255, 255, 5, 255, 1},
    {"presence_on",       "Сон за присутністю", "екран гасне, коли в кімнаті нікого немає",      1, 1, 0, 1, 0},
    {"presence_action",   "Дія без присутності", "коли нікого довше таймауту",                   0, 0, 0, 1, 2},
    {"presence_dim",      "Яскравість у сні", "використовується при «приглушити»",               15, 15, 0, 128, 1},
    {"presence_timeout",  "Час без присутності, с", "чекати перед сном",                         60, 60, 5, 3600, 1},
    {"presence_dist",     "Поріг відстані, мм", "ближче порогу = людина поруч",               1500, 1500, 200, 4000, 1},
    {"lux_theme",         "Темна тема за освітленістю", "темна, коли lux нижче порогу",           1, 1, 0, 1, 0},
    {"lux_theme_thresh",  "Поріг темної теми, lx", "крок 0.01 lx; темна тема, коли lux нижче порогу", 500, 500, 1, 100000, 4},
    {"lux_bright_max",    "Повна яскравість при, lx", "крок 0.01 lx; при цьому lux яскравість максимальна", 10000, 10000, 10, 100000, 4},
    {"bg_opa_dark",       "Фон: непрозорість, темна тема", "% (0 — фон не видно, 100 — повністю)", 100, 100, 0, 100, 1},
    {"bg_opa_light",      "Фон: непрозорість, світла тема", "% (0 — фон не видно, 100 — повністю)", 44, 44, 0, 100, 1},
    {"card_opa_dark",     "Вікна: непрозорість, темна тема", "% (0 — прозорі, 100 — повністю)", 50, 50, 0, 100, 1},
    {"card_opa_light",    "Вікна: непрозорість, світла тема", "% (0 — прозорі, 100 — повністю)", 50, 50, 0, 100, 1},
    {"screensaver",       "Скрінсейвер", "коли екран спить — притемнений фон + годинник по центру (замість тьмяного дашборда)", 1, 1, 0, 1, 0},
    {"screensaver_lux",   "Скрінсейвер: підсвітка за lux", "підсвітка скрінсейвера залежить від освітленості (між нижнім і верхнім порогом)", 1, 1, 0, 1, 0},
    {"screensaver_lux_min", "Скрінсейвер: нижній поріг, lx", "крок 0.01 lx; на цьому рівні й нижче — мінімальна підсвітка (screensaver_bright_min)", 0, 0, 0, 99999, 4},
    {"screensaver_lux_max", "Скрінсейвер: верхній поріг, lx", "крок 0.01 lx; на цьому рівні й вище — screensaver_bright_max", 1000, 1000, 1, 100000, 4},
    {"screensaver_bright_min", "Скрінсейвер: мін. яскравість", "нижня межа підсвітки скрінсейвера при темряві (0–255)", 10, 10, 0, 255, 1},
    {"screensaver_bright_max", "Скрінсейвер: макс. яскравість", "верхня межа підсвітки скрінсейвера при світлі (0–255)", 96, 96, 0, 255, 1},
    {"weather_on",        "Погода на скрінсейвері", "іконка, температура й опис стану внизу екрана",    1, 1, 0, 1, 0},
    {"assistant_on",      "Голосовий асистент", "слухати wake word («Алекса») і відповідати на команди", 1, 1, 0, 1, 0},
    {"mic_on",            "Мікрофон", "фізичний запис із мікрофона; без нього асистент не слухає",    1, 1, 0, 1, 0},
    {"assist_start",      "Асистент: початок", "початок вікна роботи (Київ, HH:MM)",                 480, 480, 0, 1439, 3},
    {"assist_end",        "Асистент: кінець", "кінець вікна роботи (Київ, HH:MM)",                  1260, 1260, 0, 1439, 3},
    {"wake_threshold",    "Поріг wake word, %", "середній скор детектора; вище — менше хибних спрацювань (50–95)", 70, 70, 50, 95, 1},
    {"mic_gain",          "Чутливість мікрофона, %", "підсилення ADC (0–100); менше — тихіше й менше шуму", 70, 70, 0, 100, 1},
    {"volume",            "Гучність асистента, %", "TTS і звук активації (0–100)",                   100, 100, 0, 100, 1},
    {"overlay_return_sec", "Час повернення вікна, с", "скільки секунд показувати вікно; 0 — не повертати автоматично", 30, 30, 0, 3600, 1},
    {"overlay_hold_dist_mm", "Не повертати, якщо відстань ≤, мм", "0 — вимкнено; поки датчик присутності бачить людину ближче порогу, вікно не закривається", 0, 0, 0, 4000, 1},
};

/* kind 3 settings are minutes-since-midnight, shown/edited as HH:MM; kind 4 are centilux (val = lx * 100) */
static int setting_parse_time(const char * s);
static void settings_normalize_lux(void);

static void setting_format_value(int val, int kind, char * out, size_t cap)
{
    if(kind == 4) snprintf(out, cap, "%.2f", val / 100.0f);
    else snprintf(out, cap, "%d", val);
}

static int setting_parse_value(const setting_t * st, const char * s)
{
    while(*s == ' ' || *s == '\t') s++;
    if(st->kind == 3) return setting_parse_time(s);
    if(st->kind == 4) {
        char * end = NULL;
        float v = strtof(s, &end);
        while(end && (*end == ' ' || *end == '\t')) end++;
        if(end == s || (end && *end)) return -1;
        return (int)lroundf(v * 100.0f);
    }
    char * end = NULL;
    long v = strtol(s, &end, 10);
    while(end && (*end == ' ' || *end == '\t')) end++;
    if(end == s || (end && *end)) return -1;
    if(v < -1000000 || v > 1000000) return -1;
    return (int)v;
}

static void settings_write_file(FILE * f)
{
    for(int i = 0; i < S_COUNT; i++) {
        if(settings[i].kind == 4) fprintf(f, "%s=%.2f\n", settings[i].key, settings[i].val / 100.0f);
        else fprintf(f, "%s=%d\n", settings[i].key, settings[i].val);
    }
}

static void settings_save_now(void)
{
    FILE * f = fopen(SETTINGS_FILE ".tmp", "w");
    if(!f) return;
    settings_write_file(f);
    if(fclose(f) != 0) { remove(SETTINGS_FILE ".tmp"); return; }
    chmod(SETTINGS_FILE ".tmp", 0600);
    if(rename(SETTINGS_FILE ".tmp", SETTINGS_FILE) != 0) remove(SETTINGS_FILE ".tmp");
}

static void setting_time_text(int mins, char * out, size_t cap)
{
    if(mins < 0) mins = 0;
    if(mins > 1439) mins = 1439;
    snprintf(out, cap, "%02d:%02d", mins / 60, mins % 60);
}

/* "HH:MM" (or plain minutes 0..1439) -> minutes; -1 when invalid */
static int setting_parse_time(const char * s)
{
    int h = 0, m = 0;
    while(*s == ' ') s++;
    if(strchr(s, ':')) {
        if(sscanf(s, "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60) return h * 60 + m;
        return -1;
    }
    char * end = NULL;
    long v = strtol(s, &end, 10);
    while(end && *end == ' ') end++;
    if(end == s || (end && *end)) return -1;
    if(v < 0 || v > 1439) return -1;
    return (int)v;
}

static void settings_load(void)
{
    for(int i = 0; i < S_COUNT; i++) settings[i].val = settings[i].def;
    FILE * f = fopen(SETTINGS_FILE, "r");
    if(!f) return;
    char line[256];
    while(fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while(n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if(!n || line[0] == '#') continue;
        char * eq = strchr(line, '=');
        if(!eq) continue;
        *eq = 0;
        for(int i = 0; i < S_COUNT; i++) {
            if(strcmp(settings[i].key, line) == 0) {
                int v = setting_parse_value(&settings[i], eq + 1);
                if(v < 0) continue;
                if(v < settings[i].min) v = settings[i].min;
                if(v > settings[i].max) v = settings[i].max;
                settings[i].val = v;
            }
        }
    }
    fclose(f);
    settings_normalize_lux();
}

/* keep the screensaver lux thresholds ordered: max must be above min */
static void settings_normalize_lux(void)
{
    if(settings[S_SS_LUX_MAX].val <= settings[S_SS_LUX_MIN].val) {
        if(settings[S_SS_LUX_MIN].val < settings[S_SS_LUX_MAX].max)
            settings[S_SS_LUX_MAX].val = settings[S_SS_LUX_MIN].val + 1;
        else
            settings[S_SS_LUX_MIN].val = settings[S_SS_LUX_MAX].val - 1;
    }
    if(settings[S_SS_BRIGHT_MAX].val < settings[S_SS_BRIGHT_MIN].val)
        settings[S_SS_BRIGHT_MAX].val = settings[S_SS_BRIGHT_MIN].val;
}

static void settings_apply_audio(void)
{
    int alc = (settings[S_MIC_GAIN].val * 31 + 50) / 100;
    if(alc < 0) alc = 0;
    if(alc > 31) alc = 31;
    char cmd[320];
    snprintf(cmd, sizeof cmd,
        "amixer -q sset 'ADC ALC Group 2 Left' %d >/dev/null 2>&1; "
        "amixer -q sset 'ADC ALC Group 2 Right' %d >/dev/null 2>&1", alc, alc);
    int rc = system(cmd);
    wake_local_set_cutoff_pct(settings[S_WAKE_THRESH].val);
    fprintf(stderr, "settings: wake_threshold=%d%% mic_gain=%d%% (alc=%d) volume=%d%% amixer_rc=%d\n",
            settings[S_WAKE_THRESH].val, settings[S_MIC_GAIN].val, alc,
            settings[S_VOLUME].val, rc);
    fflush(stderr);
}

/* ---------- sensors / backlight state ---------- */
#define SENS_LIGHT_RAW  "/sys/bus/iio/devices/iio:device1/in_illuminance_raw"
#define SENS_LIGHT_SCL  "/sys/bus/iio/devices/iio:device1/in_illuminance_scale"
#define SENS_DIST_RAW   "/sys/bus/iio/devices/iio:device2/in_distance_raw"
#define BL_DIR          "/sys/class/backlight/backlight/"

static float lux_scale = 0.025f;
static float lux_sm = -1.0f;      /* smoothed lux, <0 = unknown */
static int   dist_mm = -1;        /* mm, -1 unknown */
static int   presence_now = 0;
static int   backlight_max = 255;
static int   backlight_now = -1;
static int   bl_target = -1;
static int   screen_sleeping = 0;
static int   pre_sleep_brightness = 200;
static int   last_lux_dark = 0;
static uint32_t last_activity = 0;

/* ---------- wifi helpers (wpa_cli, sysfs) ---------- */
typedef struct { char ssid[64], state[24], ip[40], mac[24]; int rssi, speed, freq, ok; } wifi_info_t;

static bool wifi_iface_up(void)
{
    char b[16] = {0};
    FILE * f = fopen("/sys/class/net/wlan0/operstate", "r");
    if(!f) return false;
    bool up = fgets(b, sizeof b, f) && b[0] == 'u';
    fclose(f);
    if(!up) return false;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if(fd < 0) return false;
    struct ifreq ifr;
    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, "wlan0", IFNAMSIZ - 1);
    bool has_ip = ioctl(fd, SIOCGIFADDR, &ifr) == 0;
    close(fd);
    return has_ip;
}

static void wifi_default_gw(char * out, size_t n)
{
    out[0] = 0;
    FILE * f = fopen("/proc/net/route", "r");
    if(!f) return;
    char line[256];
    if(fgets(line, sizeof line, f)) {
        while(fgets(line, sizeof line, f)) {
            char iface[16]; unsigned long dest, gw, flags;
            if(sscanf(line, "%15s %lx %lx %lx", iface, &dest, &gw, &flags) == 4 &&
               strcmp(iface, "wlan0") == 0 && dest == 0 && (flags & 2)) {
                struct in_addr a;
                a.s_addr = (uint32_t)gw;   /* /proc/net/route prints the be32 address as host-order number */
                inet_ntop(AF_INET, &a, out, (socklen_t)n);
                break;
            }
        }
    }
    fclose(f);
}

static void wifi_info_get(wifi_info_t * w)
{
    memset(w, 0, sizeof *w);
    FILE * f = popen("/usr/sbin/wpa_cli -i wlan0 status 2>/dev/null", "r");
    if(f) {
        char line[256];
        while(fgets(line, sizeof line, f)) {
            char * nl = strchr(line, '\n'); if(nl) *nl = 0;
            if(strncmp(line, "ssid=", 5) == 0) snprintf(w->ssid, sizeof w->ssid, "%s", line + 5);
            else if(strncmp(line, "wpa_state=", 10) == 0) snprintf(w->state, sizeof w->state, "%s", line + 10);
            else if(strncmp(line, "ip_address=", 11) == 0) snprintf(w->ip, sizeof w->ip, "%s", line + 11);
            else if(strncmp(line, "address=", 8) == 0) snprintf(w->mac, sizeof w->mac, "%s", line + 8);
        }
        pclose(f);
    }
    w->ok = strcmp(w->state, "COMPLETED") == 0;
    if(w->ok) {
        f = popen("/usr/sbin/wpa_cli -i wlan0 signal_poll 2>/dev/null", "r");
        if(f) {
            char line[128];
            while(fgets(line, sizeof line, f)) {
                int v;
                if(sscanf(line, "RSSI=%d", &v) == 1) w->rssi = v;
                else if(sscanf(line, "LINKSPEED=%d", &v) == 1) w->speed = v;
                else if(sscanf(line, "FREQUENCY=%d", &v) == 1) w->freq = v;
            }
            pclose(f);
        }
    }
}

static void ha_load_config(void)
{
    FILE *f = fopen(UI_CONFIG, "r");
    if(!f) { fprintf(stderr, "no config %s\n", UI_CONFIG); return; }
    char line[1024];
    while(fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while(n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if(strncmp(line, "ha_url=", 7) == 0) {
            const char *u = line + 7;
            if(strncmp(u, "http://", 7) == 0) u += 7;
            const char *slash = strchr(u, '/');
            char hostport[80];
            size_t hl = slash ? (size_t)(slash - u) : strlen(u);
            if(hl >= sizeof hostport) hl = sizeof hostport - 1;
            memcpy(hostport, u, hl); hostport[hl] = 0;
            char *colon = strchr(hostport, ':');
            if(colon) { *colon = 0; ha_port = atoi(colon + 1); } else ha_port = 8123;
            strncpy(ha_host, hostport, sizeof ha_host - 1);
        }
        else if(strncmp(line, "ha_token=", 9) == 0) {
            strncpy(ha_token, line + 9, sizeof ha_token - 1);
        }
        else if(strncmp(line, "theme_mode=", 11) == 0) {
            const char * m = line + 11;
            theme_mode = strncmp(m, "light", 5) == 0 ? 1 : (strncmp(m, "dark", 4) == 0 ? 2 : 0);
        }
        else if(strncmp(line, "wake_host=", 10) == 0) {
            strncpy(wake_host, line + 10, sizeof wake_host - 1);
        }
        else if(strncmp(line, "wake_port=", 10) == 0) {
            int wp = atoi(line + 10);
            if(wp > 0 && wp < 65536) wake_port = wp;
        }
    }
    fclose(f);
    ha_enabled = ha_host[0] && ha_token[0];
    fprintf(stderr, "ha config: host=%s port=%d token=%s enabled=%d\n",
            ha_host, ha_port, ha_token[0] ? "set" : "none", (int)ha_enabled);
}

static void dechunk(const char *body, char *out, size_t out_sz)
{
    size_t o = 0;
    const char *p = body;
    while(*p && o < out_sz - 1) {
        char *end = NULL;
        long n = strtol(p, &end, 16);
        if(end == p || n < 0) break;
        p = end;
        if(p[0] == '\r' && p[1] == '\n') p += 2; else break;
        if(n == 0) break;
        size_t take = (size_t)n;
        if(o + take > out_sz - 1) take = out_sz - 1 - o;
        memcpy(out + o, p, take); o += take;
        p += n;
        if(p[0] == '\r' && p[1] == '\n') p += 2;
    }
    out[o] = 0;
}


/* set system clock from an HTTP Date header (the panel has no RTC) */
static void set_time_from_date_hdr(const char * buf)
{
    const char * d = strstr(buf, "\r\nDate: ");
    if(!d) return;
    d += 8;
    char wday[8], mon[8]; int day = 0, yr = 0, hh = 0, mm = 0, ss = 0;
    if(sscanf(d, "%7s %d %7s %d %d:%d:%d", wday, &day, mon, &yr, &hh, &mm, &ss) != 7) return;
    static const char * mons[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    int mi = -1;
    for(int i = 0; i < 12; i++) if(strncmp(mon, mons[i], 3) == 0) mi = i;
    if(mi < 0) return;
    struct tm t; memset(&t, 0, sizeof t);
    t.tm_year = yr - 1900; t.tm_mon = mi; t.tm_mday = day;
    t.tm_hour = hh; t.tm_min = mm; t.tm_sec = ss;
    time_t tt = timegm(&t);
    if(tt <= 1000000000) return;
    time_t now = time(NULL);
    if(tt > now + 2 || tt < now - 2) {
        struct timeval tv = { tt, 0 };
        settimeofday(&tv, NULL);
    }
    time_known = true;
    theme_check_time();          /* clock is real now: auto theme can decide */
}

static bool http_get(const char *path, char *out, size_t out_sz)
{
    struct addrinfo hints; memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    char portstr[16]; snprintf(portstr, sizeof portstr, "%d", ha_port);
    struct addrinfo *res = NULL;
    if(getaddrinfo(ha_host, portstr, &hints, &res) != 0 || !res) return false;
    int fd = socket(res->ai_family, res->ai_socktype, 0);
    struct timeval tv = {2, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    int rc = connect(fd, res->ai_addr, res->ai_addrlen);
    freeaddrinfo(res);
    if(rc != 0) { close(fd); return false; }

    char req[1200];
    int rn = snprintf(req, sizeof req,
        "GET %s HTTP/1.1\r\nHost: %s:%d\r\nAuthorization: Bearer " "%s" "\r\nConnection: close\r\n\r\n",
        path, ha_host, ha_port, ha_token);
    if(write(fd, req, (size_t)rn) != rn) { close(fd); return false; }

    static char buf[8192];
    size_t len = 0;
    while(len < sizeof(buf) - 1) {
        ssize_t r = read(fd, buf + len, sizeof(buf) - 1 - len);
        if(r <= 0) break;
        len += (size_t)r;
    }
    close(fd);
    buf[len] = 0;

    char *hdr_end = strstr(buf, "\r\n\r\n");
    if(!hdr_end) return false;
    set_time_from_date_hdr(buf);
    bool chunked = false;
    { char save = *hdr_end; *hdr_end = 0; chunked = strstr(buf, "Transfer-Encoding: chunked") != NULL; *hdr_end = save; }
    char *body = hdr_end + 4;
    if(chunked) dechunk(body, out, out_sz);
    else { strncpy(out, body, out_sz - 1); out[out_sz - 1] = 0; }
    return true;
}

static bool json_get(const char *json, const char *key, char *out, size_t n)
{
    char pat[96]; snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(json, pat);
    if(!p) return false;
    p += strlen(pat);
    while(*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if(*p != ':') return false;
    p++;
    while(*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    size_t o = 0;
    if(*p == '"') {
        p++;
        while(*p && *p != '"' && o < n - 1) {
            if(*p == '\\' && p[1]) p++;
            out[o++] = *p++;
        }
    } else {
        while(*p && *p != ',' && *p != '}' && *p != ']' && o < n - 1) out[o++] = *p++;
    }
    out[o] = 0;
    return true;
}

static float val_or_nan(const char *s)
{
    if(strncmp(s, "unav", 4) == 0 || strncmp(s, "unk", 3) == 0) return NAN;
    return (float)strtod(s, NULL);
}

static bool ha_fetch_state(const char *entity, char *out, size_t n)
{
    char path[256], body[2048];
    snprintf(path, sizeof path, "/api/states/%s", entity);
    if(!http_get(path, body, sizeof body)) return false;
    if(!json_get(body, "state", out, n)) return false;
    return true;
}

/* POST JSON to the HA REST API (used for service calls, e.g. light.turn_on) */
static bool http_post(const char *path, const char *body, char *out, size_t out_sz)
{
    struct addrinfo hints; memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    char portstr[16]; snprintf(portstr, sizeof portstr, "%d", ha_port);
    struct addrinfo *res = NULL;
    if(getaddrinfo(ha_host, portstr, &hints, &res) != 0 || !res) return false;
    int fd = socket(res->ai_family, res->ai_socktype, 0);
    struct timeval tv = {2, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    int rc = connect(fd, res->ai_addr, res->ai_addrlen);
    freeaddrinfo(res);
    if(rc != 0) { close(fd); return false; }

    char req[2600];
    int rn = snprintf(req, sizeof req,
        "POST %s HTTP/1.1\r\nHost: %s:%d\r\nAuthorization: Bearer " "%s" "\r\n"
        "Content-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
        path, ha_host, ha_port, ha_token, (int)strlen(body), body);
    if(rn <= 0 || rn >= (int)sizeof req) { close(fd); return false; }
    if(write(fd, req, (size_t)rn) != rn) { close(fd); return false; }

    static char buf[8192];
    size_t len = 0;
    while(len < sizeof(buf) - 1) {
        ssize_t r = read(fd, buf + len, sizeof(buf) - 1 - len);
        if(r <= 0) break;
        len += (size_t)r;
    }
    close(fd);
    buf[len] = 0;
    bool ok = strncmp(buf, "HTTP/1.1 2", 10) == 0;
    char *hdr_end = strstr(buf, "\r\n\r\n");
    if(out && out_sz) {
        if(hdr_end) { strncpy(out, hdr_end + 4, out_sz - 1); out[out_sz - 1] = 0; }
        else out[0] = 0;
    }
    return ok;
}

/* GET with a large response buffer (24h power history is ~50-100 KB). Returns a static buffer. */
static char * http_get_large(const char * path)
{
    static char raw[300000];
    static char out[300000];
    if(!ha_enabled) return NULL;
    struct addrinfo hints; memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    char portstr[16]; snprintf(portstr, sizeof portstr, "%d", ha_port);
    struct addrinfo *res = NULL;
    if(getaddrinfo(ha_host, portstr, &hints, &res) != 0 || !res) return NULL;
    int fd = socket(res->ai_family, res->ai_socktype, 0);
    struct timeval tv = {3, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    int rc = connect(fd, res->ai_addr, res->ai_addrlen);
    freeaddrinfo(res);
    if(rc != 0) { close(fd); return NULL; }
    char req[1200];
    int rn = snprintf(req, sizeof req,
        "GET %s HTTP/1.1\r\nHost: %s:%d\r\nAuthorization: Bearer " "%s" "\r\nConnection: close\r\n\r\n",
        path, ha_host, ha_port, ha_token);
    if(rn <= 0 || rn >= (int)sizeof req) { close(fd); return NULL; }
    if(write(fd, req, (size_t)rn) != rn) { close(fd); return NULL; }
    size_t len = 0;
    while(len < sizeof(raw) - 1) {
        ssize_t r = read(fd, raw + len, sizeof(raw) - 1 - len);
        if(r <= 0) break;
        len += (size_t)r;
    }
    close(fd);
    raw[len] = 0;
    char * hdr_end = strstr(raw, "\r\n\r\n");
    if(!hdr_end) return NULL;
    set_time_from_date_hdr(raw);
    bool chunked = false;
    { char save = *hdr_end; *hdr_end = 0; chunked = strstr(raw, "Transfer-Encoding: chunked") != NULL; *hdr_end = save; }
    char * body = hdr_end + 4;
    if(chunked) { dechunk(body, out, sizeof out); return out; }
    return body;
}

/* ---- weather condition helpers (shared by screensaver and Home page) ---- */
static const char * weather_icon_for(const char * cond)
{
    if(!cond) return "\uE2BD";
    if(!strcmp(cond, "sunny")) return "\uE430";
    if(!strcmp(cond, "clear-night")) return "\uE1F9";
    if(!strcmp(cond, "partlycloudy")) return "\uF172";
    if(!strcmp(cond, "cloudy")) return "\uE2BD";
    if(!strcmp(cond, "rainy") || !strcmp(cond, "pouring")) return "\uF176";
    if(!strcmp(cond, "snowy") || !strcmp(cond, "snowy-rainy")) return "\uEB3B";
    if(!strcmp(cond, "fog")) return "\uE818";
    if(!strcmp(cond, "windy") || !strcmp(cond, "windy-variant")) return "\uEFD8";
    if(!strncmp(cond, "lightning", 9)) return "\uEBDB";
    if(!strcmp(cond, "hail")) return "\uE9B1";
    return "\uE2BD";
}

static const char * weather_uk_for(const char * cond)
{
    if(!cond) return "";
    if(!strcmp(cond, "sunny")) return "Сонячно";
    if(!strcmp(cond, "clear-night")) return "Ясно";
    if(!strcmp(cond, "partlycloudy")) return "Хмарно з проясненнями";
    if(!strcmp(cond, "cloudy")) return "Хмарно";
    if(!strcmp(cond, "rainy")) return "Дощ";
    if(!strcmp(cond, "pouring")) return "Сильний дощ";
    if(!strcmp(cond, "snowy")) return "Сніг";
    if(!strcmp(cond, "snowy-rainy")) return "Сніг із дощем";
    if(!strcmp(cond, "fog")) return "Туман";
    if(!strcmp(cond, "windy") || !strcmp(cond, "windy-variant")) return "Вітряно";
    if(!strncmp(cond, "lightning", 9)) return "Гроза";
    if(!strcmp(cond, "hail")) return "Град";
    if(!strcmp(cond, "exceptional")) return "Незвичайна погода";
    return cond;
}

/* The panel slider shows 1..100% for an on light; HA stores brightness 0..255. */
static int light_pct_from_state(int on, int bri)
{
    if(!on) return 0;
    int pct = (bri * 100 + 127) / 255;
    if(pct < 1) pct = 1;
    if(pct > 100) pct = 100;
    return pct;
}

/* fetch the weather entity (web-configurable via entities.ini -> weather_entity) */
static void weather_refresh(void)
{
    if(!ha_enabled) { w_valid = false; return; }
    const char * ent = ENT("weather_entity");
    if(!ent || !ent[0]) { w_valid = false; return; }
    char path[256], body[2048], v[64];
    snprintf(path, sizeof path, "/api/states/%s", ent);
    if(!http_get(path, body, sizeof body)) return;   /* keep the last good values on a transient error */
    char cond[48];
    if(!json_get(body, "state", cond, sizeof cond)) { w_valid = false; return; }
    strncpy(w_cond, cond, sizeof w_cond - 1); w_cond[sizeof w_cond - 1] = 0;
    w_temp = NAN; w_unit[0] = 0;
    if(json_get(body, "temperature", v, sizeof v) && strncmp(v, "null", 4) != 0) {
        float t = (float)strtod(v, NULL);
        if(!isnan(t)) w_temp = t;
    }
    if(json_get(body, "temperature_unit", v, sizeof v) && v[0]) strncpy(w_unit, v, sizeof w_unit - 1);
    w_unit[sizeof w_unit - 1] = 0;
    if(!w_unit[0]) strcpy(w_unit, "\u00B0C");
    w_valid = true;
}

static void ui_update_weather(void)
{
    if(!ss_weather_row) return;
    if(!w_valid || !w_cond[0] || !settings[S_WEATHER].val) { lv_obj_add_flag(ss_weather_row, LV_OBJ_FLAG_HIDDEN); return; }
    const char * icon = weather_icon_for(w_cond);
    const char * uk = weather_uk_for(w_cond);
    lv_label_set_text(ss_weather_icon, icon);
    lv_label_set_text(ss_weather_cond, uk);
    if(isnan(w_temp)) lv_label_set_text(ss_weather_temp, "");
    else lv_label_set_text_fmt(ss_weather_temp, "%.1f%s", w_temp, w_unit);
    lv_obj_remove_flag(ss_weather_row, LV_OBJ_FLAG_HIDDEN);
}


/* ================= Home page data (HA) ================= */
static time_t parse_iso_utc(const char * s)
{
    if(!s) return 0;
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0;
    if(sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) < 6) return 0;
    struct tm tm; memset(&tm, 0, sizeof tm);
    tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d;
    tm.tm_hour = h; tm.tm_min = mi; tm.tm_sec = se;
    time_t t = timegm(&tm);
    const char * p = strchr(s, 'T');
    if(p) {
        p++;
        while(*p && *p != '+' && *p != '-' && *p != 'Z') p++;
        if(*p == '+' || *p == '-') {
            int sign = (*p == '+') ? 1 : -1;
            int oh = 0, om = 0;
            if(sscanf(p + 1, "%d:%d", &oh, &om) >= 1) t -= (time_t)sign * (oh * 3600 + om * 60);
        }
    }
    return t;
}

static bool ha_house_state(const char * entity, char * body, size_t n)
{
    if(!ha_enabled || !entity || !entity[0]) return false;
    char path[220];
    snprintf(path, sizeof path, "/api/states/%s", entity);
    return http_get(path, body, n);
}

static void house_refresh_states(void)
{
    if(!ha_enabled) return;
    char key[40], path[220], body[2048], v[64];
    uint32_t tick = lv_tick_get();

    /* 12 lights */
    for(int i = 0; i < HOUSE_N_LIGHTS; i++) {
        snprintf(key, sizeof key, "home_light_%d_entity", i + 1);
        const char * e = ENT(key);
        if(!e || !e[0]) { h_lights_on[i] = -1; continue; }
        snprintf(path, sizeof path, "/api/states/%s", e);
        if(!http_get(path, body, sizeof body)) continue;
        if(!json_get(body, "state", v, sizeof v)) continue;
        int on = (strcmp(v, "on") == 0) ? 1 : 0;
        if(h_lights_pend[i] >= 0 && (int32_t)(h_lights_pend_until[i] - tick) > 0) {
            if(on == h_lights_pend[i]) h_lights_pend[i] = -1;
            else continue;
        } else h_lights_pend[i] = -1;
        h_lights_on[i] = on;
    }

    /* TV switch */
    const char * tv = ENT("home_tv");
    if(tv && tv[0]) {
        snprintf(path, sizeof path, "/api/states/%s", tv);
        if(http_get(path, body, sizeof body) && json_get(body, "state", v, sizeof v)) {
            int on = (strcmp(v, "on") == 0) ? 1 : 0;
            if(h_tv_pend >= 0 && (int32_t)(h_tv_pend_until - tick) > 0) {
                if(on == h_tv_pend) { h_tv_pend = -1; h_tv_on = on; }
            } else { h_tv_pend = -1; h_tv_on = on; }
        }
    } else h_tv_on = -1;

    /* climate */
    const char * cl = ENT("home_climate");
    if(cl && cl[0]) {
        snprintf(path, sizeof path, "/api/states/%s", cl);
        if(http_get(path, body, sizeof body) && json_get(body, "state", v, sizeof v)) {
            int mode = 2;
            if(!strcmp(v, "heat")) mode = 0;
            else if(!strcmp(v, "cool")) mode = 1;
            if(h_clim_pend_mode >= 0 && (int32_t)(h_clim_pend_mode_until - tick) > 0) {
                if(mode == h_clim_pend_mode) { h_clim_pend_mode = -1; h_clim_mode = mode; }
            } else { h_clim_pend_mode = -1; h_clim_mode = mode; }
            if(json_get(body, "current_temperature", v, sizeof v)) {
                float x = (float)strtod(v, NULL); if(!isnan(x)) h_clim_cur = x;
            }
            if(json_get(body, "temperature", v, sizeof v)) {
                float x = (float)strtod(v, NULL);
                if(!isnan(x)) {
                    if(h_clim_pend_target == h_clim_pend_target && !isnan(h_clim_pend_target) &&
                       (int32_t)(h_clim_pend_target_until - tick) > 0) {
                        if(fabsf(x - h_clim_pend_target) < 0.05f) {
                            h_clim_pend_target = NAN; h_clim_target = x;
                        }
                    } else { h_clim_pend_target = NAN; h_clim_target = x; }
                }
            }
            if(json_get(body, "hvac_action", v, sizeof v)) strncpy(h_clim_action, v, sizeof h_clim_action - 1);
            h_clim_action[sizeof h_clim_action - 1] = 0;
        }
    } else { h_clim_mode = -1; h_clim_cur = h_clim_target = NAN; }

    /* boiler */
    const char * bo = ENT("home_boiler");
    if(bo && bo[0]) {
        snprintf(path, sizeof path, "/api/states/%s", bo);
        if(http_get(path, body, sizeof body) && json_get(body, "state", v, sizeof v)) {
            int mode = -1;
            for(int i = 0; i < 4; i++) if(strcmp(v, h_boiler_mode_key[i]) == 0) { mode = i; break; }
            if(h_boiler_pend_mode >= 0 && (int32_t)(h_boiler_pend_mode_until - tick) > 0) {
                if(mode == h_boiler_pend_mode) { h_boiler_pend_mode = -1; h_boiler_mode = mode; }
            } else { h_boiler_pend_mode = -1; h_boiler_mode = mode; }
            if(json_get(body, "temperature", v, sizeof v)) {
                float x = val_or_nan(v);
                if(!isnan(x)) {
                    if(!isnan(h_boiler_pend_target) && (int32_t)(h_boiler_pend_target_until - tick) > 0) {
                        if(fabsf(x - h_boiler_pend_target) < 0.05f) {
                            h_boiler_pend_target = NAN; h_boiler_target = x;
                        }
                    } else { h_boiler_pend_target = NAN; h_boiler_target = x; }
                }
            }
        }
    } else { h_boiler_mode = -1; h_boiler_target = NAN; }
    const char * bws = ENT("home_boiler_warm_water");
    if(bws && bws[0] && ha_house_state(bws, body, sizeof body) && json_get(body, "state", v, sizeof v) &&
       strcmp(v, "unknown") != 0 && strcmp(v, "unavailable") != 0) {
        strncpy(h_boiler_warm, v, sizeof h_boiler_warm - 1); h_boiler_warm[sizeof h_boiler_warm - 1] = 0;
    } else h_boiler_warm[0] = 0;
    const char * bts = ENT("home_boiler_time");
    if(bts && bts[0] && ha_house_state(bts, body, sizeof body) && json_get(body, "state", v, sizeof v) &&
       strcmp(v, "unknown") != 0 && strcmp(v, "unavailable") != 0) {
        strncpy(h_boiler_time, v, sizeof h_boiler_time - 1); h_boiler_time[sizeof h_boiler_time - 1] = 0;
    } else h_boiler_time[0] = 0;
    const char * bhs = ENT("home_boiler_heating");
    if(bhs && bhs[0] && ha_house_state(bhs, body, sizeof body) && json_get(body, "state", v, sizeof v)) {
        if(strcmp(v, "on") == 0) h_boiler_heating = 1;
        else if(strcmp(v, "off") == 0) h_boiler_heating = 0;
        else h_boiler_heating = -1;
    } else h_boiler_heating = -1;

    /* today's energy */
    const char * en = ENT("home_energy_today");
    if(en && en[0] && ha_house_state(en, body, sizeof body) && json_get(body, "state", v, sizeof v)) {
        float x = (float)strtod(v, NULL); if(!isnan(x)) h_en_today = x;
    } else if(!en || !en[0]) h_en_today = NAN;

    /* HA version + update indicator */
    const char * hv = ENT("home_ha_version");
    if(hv && hv[0] && ha_house_state(hv, body, sizeof body) && json_get(body, "state", v, sizeof v)) {
        strncpy(h_ha_ver, v, sizeof h_ha_ver - 1); h_ha_ver[sizeof h_ha_ver - 1] = 0;
    } else if(!hv || !hv[0]) h_ha_ver[0] = 0;
    const char * hu = ENT("home_ha_update");
    if(hu && hu[0] && ha_house_state(hu, body, sizeof body) && json_get(body, "state", v, sizeof v)) {
        h_ha_update_on = (strcmp(v, "on") == 0) ? 1 : 0;
    } else if(!hu || !hu[0]) h_ha_update_on = 0;

    h_conn_ok = (ha_enabled && ha_fail == 0) ? 1 : 0;
}

static void house_refresh_weather(void)
{
    if(!ha_enabled) { h_w_valid = false; return; }
    char we[160];
    const char * e = ENT("home_weather");
    if(!e || !e[0]) { h_w_valid = false; h_fc_n = 0; return; }
    strncpy(we, e, sizeof we - 1); we[sizeof we - 1] = 0;
    char path[220], body[2048], v[64];
    snprintf(path, sizeof path, "/api/states/%s", we);
    if(!http_get(path, body, sizeof body)) return;
    if(!json_get(body, "state", h_w_cond, sizeof h_w_cond)) return;
    h_w_temp = NAN;
    if(json_get(body, "temperature", v, sizeof v) && strncmp(v, "null", 4) != 0) {
        float t = (float)strtod(v, NULL); if(!isnan(t)) h_w_temp = t;
    }
    if(json_get(body, "temperature_unit", v, sizeof v) && v[0]) strncpy(h_w_unit, v, sizeof h_w_unit - 1);
    h_w_unit[sizeof h_w_unit - 1] = 0;
    if(!h_w_unit[0]) strcpy(h_w_unit, "\u00B0C");
    h_w_valid = true;

    char req[260];
    snprintf(req, sizeof req, "{\"entity_id\":\"%s\",\"type\":\"daily\"}", we);
    static char resp[4096];
    if(!http_post("/api/services/weather/get_forecasts?return_response", req, resp, sizeof resp)) return;
    int total = 0; h_w_low = NAN; h_fc_n = 0;
    const char * p = strstr(resp, "\"forecast\"");
    const char * arr = p ? strchr(p, '[') : NULL;
    if(arr) {
        p = arr + 1;
        for(int k = 0; k < 4; k++) {
            const char * s = strchr(p, '{');
            if(!s) break;
            const char * en = strchr(s, '}');
            if(!en) break;
            size_t len = (size_t)(en - s) + 1;
            if(len > 700) break;
            char obj[760];
            memcpy(obj, s, len); obj[len] = 0;
            char cond[32] = "", dt[40] = "", tv[32] = "", lv[32] = "";
            json_get(obj, "condition", cond, sizeof cond);
            json_get(obj, "datetime", dt, sizeof dt);
            json_get(obj, "temperature", tv, sizeof tv);
            json_get(obj, "templow", lv, sizeof lv);
            float hi = tv[0] ? (float)strtod(tv, NULL) : NAN;
            float lo = lv[0] ? (float)strtod(lv, NULL) : NAN;
            if(k == 0) {
                h_w_low = lo;
            } else if(k <= 3) {
                house_fc_t * f = &h_fc[k - 1];
                strncpy(f->cond, cond, sizeof f->cond - 1); f->cond[sizeof f->cond - 1] = 0;
                strncpy(f->date, dt, sizeof f->date - 1); f->date[sizeof f->date - 1] = 0;
                f->temp = hi;
                h_fc_n = k;
            }
            total++;
            p = en + 1;
        }
    }
    if(total == 0) h_fc_n = 0;
}

static void house_refresh_history(void)
{
    if(!ha_enabled) return;
    const char * pe = ENT("home_consumption");
    if(!pe || !pe[0]) { h_en_hist_valid = false; return; }
    time_t now = time(NULL);
    int hh = 0, mm = 0; kyiv_hm(&hh, &mm);
    struct tm ut; gmtime_r(&now, &ut);
    int off = hh * 3600 + mm * 60 - (ut.tm_hour * 3600 + ut.tm_min * 60);
    if(off < -43200) off += 86400; else if(off > 50400) off -= 86400;
    time_t start = now - (time_t)(hh * 3600 + mm * 60 + ut.tm_sec);
    char start_s[32]; struct tm sm; gmtime_r(&start, &sm);
    strftime(start_s, sizeof start_s, "%Y-%m-%dT%H:%M:%SZ", &sm);
    char path[320];
    snprintf(path, sizeof path, "/api/history/period/%s?filter_entity_id=%s&minimal_response&no_attributes", start_s, pe);
    char * body = http_get_large(path);
    if(!body) return;
    float hourly[24]; memset(hourly, 0, sizeof hourly);
    double t_prev = 0, p_prev = 0; bool have = false;
    const char * p = body;
    for(int guard = 0; guard < 3000; guard++) {
        const char * qs = strstr(p, "\"state\":");
        if(!qs) break;
        qs += 8;
        while(*qs == ' ') qs++;
        if(*qs != '"') { p = qs; continue; }
        qs++;
        char num[32]; int n = 0;
        while(*qs && *qs != '"' && n < 31) num[n++] = *qs++;
        num[n] = 0;
        const char * lc = strstr(qs, "\"last_changed\":");
        if(!lc) break;
        lc += 15;
        while(*lc == ' ') lc++;
        if(*lc != '"') { p = lc; continue; }
        lc++;
        char ts[40]; n = 0;
        while(*lc && *lc != '"' && n < 39) ts[n++] = *lc++;
        ts[n] = 0;
        p = lc;
        if(!strcmp(num, "unavailable") || !strcmp(num, "unknown")) { have = false; continue; }
        char * end = NULL;
        double pv = strtod(num, &end);
        if(end == num || isnan(pv)) continue;
        time_t tt = parse_iso_utc(ts);
        if(tt == 0) continue;
        if(have && tt > t_prev && (tt - t_prev) < 6 * 3600) {
            double dt = (double)(tt - t_prev);
            double mid = (double)t_prev + dt * 0.5;
            long long lm = ((long long)mid + off) % 86400LL;
            if(lm < 0) lm += 86400LL;
            int lh = (int)(lm / 3600LL);
            if(lh >= 0 && lh < 24) hourly[lh] += (float)(p_prev * dt / 3600000.0);
        }
        t_prev = (double)tt; p_prev = pv; have = true;
    }
    if(have && now > t_prev && (now - t_prev) < 6 * 3600) {
        double dt = (double)(now - t_prev);
        double mid = (double)t_prev + dt * 0.5;
        long long lm = ((long long)mid + off) % 86400LL;
        if(lm < 0) lm += 86400LL;
        int lh = (int)(lm / 3600LL);
        if(lh >= 0 && lh < 24) hourly[lh] += (float)(p_prev * dt / 3600000.0);
    }
    memcpy(h_en_hourly, hourly, sizeof hourly);
    h_en_hist_valid = true;
}

static void house_refresh_all(void)
{
    house_refresh_states();
    house_refresh_weather();
    house_refresh_history();
    ui_update_house();
    ui_update_house_weather();
    ui_update_house_energy();
    ui_update_house_lights();
}

static void parse_pv_history(const char *s)
{
    pv_count = 0;
    const char *p = s;
    for(int i = 0; i < 56 && *p; i++) {
        char *end = NULL;
        float v = strtof(p, &end);
        if(end == p) break;
        pv_history[i] = v;
        pv_count = i + 1;
        p = end;
        while(*p == ' ') p++;
        if(*p == ',') p++; else break;
        while(*p == ' ') p++;
    }
}

static void ha_refresh(void)
{
    if(!ha_enabled) return;
    char s[300];
    bool ok = true;

    if(!(ok = ha_fetch_key("battery_pct", s, sizeof s))) goto fail;
    st.battery_pct = val_or_nan(s);
    if(!(ok = ha_fetch_key("pv_power", s, sizeof s))) goto fail;
    st.pv_power = val_or_nan(s);
    if(!(ok = ha_fetch_key("home_power", s, sizeof s))) goto fail;
    st.home_power = val_or_nan(s);
    if(!(ok = ha_fetch_key("battery_power", s, sizeof s))) goto fail;
    st.battery_power = val_or_nan(s);
    if(!(ok = ha_fetch_key("batt_voltage", s, sizeof s))) goto fail;
    st.batt_voltage = val_or_nan(s);
    if(!(ok = ha_fetch_key("pv_day", s, sizeof s))) goto fail;
    st.pv_day = val_or_nan(s);
    if(!(ok = ha_fetch_key("pv_rem", s, sizeof s))) goto fail;
    st.pv_rem = val_or_nan(s);
    if(!(ok = ha_fetch_key("pv_history", s, sizeof s))) goto fail;
    strncpy(st.pv_history, s, sizeof st.pv_history - 1);
    parse_pv_history(st.pv_history);
    if(!(ok = ha_fetch_key("inv_priority", s, sizeof s))) goto fail;
    strncpy(st.inv_priority, s, sizeof st.inv_priority - 1);
    if(!(ok = ha_fetch_key("inv_system_status", s, sizeof s))) goto fail;
    strncpy(st.inv_system_status, s, sizeof st.inv_system_status - 1);
    if(!(ok = ha_fetch_key("bms_rem_cap", s, sizeof s))) goto fail;
    st.bms_rem_cap = val_or_nan(s);
    /* optional main-screen extras: never fail the whole refresh */
    if(ha_fetch_key("gr2pw_power", s, sizeof s)) st.gr2pw_power = val_or_nan(s);
    {
        const char * gr = ENT("home_grid");
        char gv[64];
        if(gr[0] && ha_fetch_state(gr, gv, sizeof gv)) st.grid_off = (strcmp(gv, "off") == 0);
    }

    {
        const char * bt = ENT("batt_time");
        if(!bt[0]) {
            st.batt_status[0] = 0; st.batt_time_readable[0] = 0; st.batt_completion_date[0] = 0;
        } else {
            char path[256], body[2048];
            snprintf(path, sizeof path, "/api/states/%s", bt);
            if(!http_get(path, body, sizeof body)) { ok = false; goto fail; }
            st.batt_status[0] = 0; st.batt_time_readable[0] = 0; st.batt_completion_date[0] = 0;
            json_get(body, "status", st.batt_status, sizeof st.batt_status);
            json_get(body, "time_readable", st.batt_time_readable, sizeof st.batt_time_readable);
            json_get(body, "completion_date_human", st.batt_completion_date, sizeof st.batt_completion_date);
        }
    }

    if(!ok) goto fail;
    ha_fail = 0;
    ui_update_values();
    update_pv_chart();
    if(overlay_visible(battery_overlay)) ha_refresh_bms();
    if(overlay_visible(home_power_overlay)) ha_refresh_home();
    if(overlay_visible(inverter_overlay)) ha_refresh_inv();
    return;

fail:
    ha_fail++;
    fprintf(stderr, "ha_refresh failed (%d)\n", ha_fail);
    ui_update_values();
}

static void ha_timer_cb(lv_timer_t * t)
{
    if(ents_dirty) { ents_dirty = 0; ents_load(); weather_tick = 0; }
    if(settings_dirty) { settings_dirty = 0; apply_theme(); ui_update_weather(); settings_apply_audio(); weather_tick = 0; }
    theme_check_time();
    ha_refresh();
    if(overlay_visible(light_overlay)) { ha_refresh_light(); ui_update_light(); }
    else {
        static int lp_poll = 0;
        if(lp_poll-- <= 0) { lp_poll = 2; ha_refresh_light(); ui_update_light(); }
    }
    if(overlay_visible(house_overlay) || overlay_visible(curtain_overlay)) {
        ha_refresh_curtain();
        ui_update_curtain();
    }
    if(overlay_visible(house_overlay) || overlay_visible(home_lights_overlay)) {
        house_refresh_states();
        if(overlay_visible(house_overlay)) ui_update_house();
        if(overlay_visible(home_lights_overlay)) ui_update_house_lights();
        if(overlay_visible(house_overlay)) {
            static int wt = 0, ht = 0;
            if(wt-- <= 0) { wt = 12; house_refresh_weather(); ui_update_house_weather(); }
            if(ht-- <= 0) { ht = 12; house_refresh_history(); ui_update_house_energy(); }
        }
    }
    if(overlay_visible(home_power_overlay)) {
        static int en_ht = 0;
        if(en_ht-- <= 0) { en_ht = 12; house_refresh_history(); ui_update_house_energy(); }
    }
    if(!ha_fail && settings[S_WEATHER].val && weather_tick-- <= 0) { weather_tick = 11; weather_refresh(); ui_update_weather(); }
    lv_timer_set_period(t, ha_fail ? 15000 : 5000);
}


/* ================= web control panel (:8080) ================= */
static int hexv(char c) { if(c >= '0' && c <= '9') return c - '0'; if(c >= 'a' && c <= 'f') return c - 'a' + 10; if(c >= 'A' && c <= 'F') return c - 'A' + 10; return -1; }

static void url_decode(const char * in, char * out, size_t n)
{
    size_t o = 0;
    while(*in && o < n - 1) {
        char c = *in++;
        if(c == '+') c = ' ';
        else if(c == '%' && in[0] && in[1]) {
            int a = hexv(in[0]), b = hexv(in[1]);
            if(a >= 0 && b >= 0) { c = (char)(a * 16 + b); in += 2; }
        }
        out[o++] = c;
    }
    out[o] = 0;
}

static void html_escape(const char * in, char * out, size_t n)
{
    size_t o = 0;
    for(const char * p = in; *p && o < n - 8; p++) {
        const char * rep = NULL;
        if(*p == '&') rep = "&amp;"; else if(*p == '<') rep = "&lt;"; else if(*p == '>') rep = "&gt;"; else if(*p == '"') rep = "&quot;";
        if(rep) { size_t rl = strlen(rep); memcpy(out + o, rep, rl); o += rl; }
        else out[o++] = *p;
    }
    out[o] = 0;
}

static size_t ap(char * buf, size_t o, size_t cap, const char * fmt, ...)
{
    if(o + 1 >= cap) return cap - 1;
    va_list va;
    va_start(va, fmt);
    int n = vsnprintf(buf + o, cap - o, fmt, va);
    va_end(va);
    if(n < 0) return o;
    if((size_t)n >= cap - o) return cap - 1;
    return o + (size_t)n;
}

/* group boundaries inside ents[] (main / BMS / Електрика / Інвертор / Дім); weather_entity (82) is edited in settings */
static const int ENT_GROUP_START[6] = {0, 12, 20, 30, 41, 82};
static const char * ENT_GROUP_NAME[5] = {"Головний екран", "BMS", "Електрика", "Інвертор", "Дім"};

static const char WEB_CSS[] =
":root{color-scheme:dark}"
"*{box-sizing:border-box}"
"body{margin:0;padding:22px 16px 40px;background:#0f1115;color:#e7e9ee;font:15px/1.45 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif}"
".wrap{max-width:980px;margin:0 auto}"
"h1{font-size:23px;margin:0 0 2px;letter-spacing:.2px}"
".sub{color:#8b93a3;font-size:13px;margin:0 0 14px}"
".sub a{color:#6fd08f;text-decoration:none}"
".stats{margin:0 0 16px}"
".pill{display:inline-flex;gap:6px;align-items:center;background:#171b22;border:1px solid #232a36;border-radius:999px;padding:5px 11px;margin:0 6px 6px 0;font-size:12.5px;color:#8b93a3}"
".pill b{color:#e7e9ee;font-weight:600}"
".pill b.on{color:#5bd685}.pill b.off{color:#e08a1e}"
".card{background:#151922;border:1px solid #232a36;border-radius:14px;padding:16px 16px 12px;margin:0 0 14px}"
".card h2{font-size:13px;margin:0 0 12px;color:#8fe3ac;font-weight:600;letter-spacing:.6px;text-transform:uppercase}"
".grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(270px,1fr));gap:12px 16px}"
".field{display:flex;flex-direction:column;gap:4px;font-size:13px;color:#c6ccd8}"
".key{color:#5f6779;font-size:11px;font-family:ui-monospace,SFMono-Regular,Menlo,monospace}"
".field input[type=text],.field input[type=number],.field input[type=time],.field select{width:100%;padding:8px 10px;border-radius:8px;border:1px solid #2a3241;background:#0e1218;color:#e7e9ee;font:13px ui-monospace,SFMono-Regular,Menlo,monospace}"
".field select{font-family:inherit}"
".field input:focus,.field select:focus{outline:2px solid #2ecc71;border-color:#2ecc71}"
".check{display:flex;gap:10px;align-items:flex-start;padding:7px 0 3px}"
".check input{width:18px;height:18px;accent-color:#2ecc71;margin:2px 0 0}"
".check .t{font-size:13.5px;color:#dfe3ea}"
".check small{display:block;color:#6b7383;font-size:11.5px;margin-top:1px}"
".actions{display:flex;justify-content:flex-end;margin-top:14px}"
"button{background:#1A9C4B;border:0;color:#fff;font-weight:600;font-size:14px;padding:10px 18px;border-radius:9px;cursor:pointer}"
"button:hover{background:#25b65a}"
".foot{color:#5f6779;font-size:12px;margin-top:18px;text-align:center}"
".chips{display:flex;flex-wrap:wrap;gap:8px;margin:0 0 12px}"
".chip{background:#0f1720;border:1px solid #233042;border-radius:8px;padding:5px 9px;font-size:12px;color:#9fb3c8}"
".chip b{color:#dbe7f3;font-weight:600}"
    ".chip b.on{color:#5bd685}.chip b.off{color:#e08a1e}"
".wifi-form{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:10px 14px;align-items:end}"
".wifi-form .actions{margin-top:0}"
".field input[type=password]{width:100%;padding:8px 10px;border-radius:8px;border:1px solid #2a3241;background:#0e1218;color:#e7e9ee;font:13px ui-monospace,SFMono-Regular,Menlo,monospace}"
".warn{color:#c8933a;font-size:12px;margin:10px 0 0}"
".scanlist{display:flex;flex-wrap:wrap;gap:6px;margin:2px 0 12px}"
".scanlist .chip{cursor:pointer}"
".scanlist .chip:hover{border-color:#2ecc71}"
".tabs{display:flex;gap:6px;overflow-x:auto;padding:2px 0 14px;position:sticky;top:0;background:#0f1115;z-index:5;scrollbar-width:thin}"
".tabbtn{background:#171b22;border:1px solid #232a36;color:#9fb3c8;font:600 13px/1.2 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif;padding:9px 12px;border-radius:9px;cursor:pointer;white-space:nowrap;flex:0 0 auto}"
".tabbtn:hover{border-color:#2ecc71;color:#dfe3ea}"
".tabbtn.active{background:#1A9C4B;border-color:#1A9C4B;color:#fff}"
".tabpane{display:none}.tabpane.active{display:block}"
".tabintro{color:#8b93a3;font-size:13px;line-height:1.5;margin:0 0 14px;max-width:780px}"
".desc{color:#8b93a3;font-size:12.5px;line-height:1.5;margin:0 0 12px}"
".card h2{margin-bottom:8px}"
"details.group{background:#12161e;border:1px solid #232a36;border-radius:12px;padding:12px 14px;margin:0 0 12px}"
"details.group>summary{cursor:pointer;color:#8fe3ac;font-weight:600;font-size:12.5px;letter-spacing:.6px;text-transform:uppercase;list-style-position:outside}"
"details.group[open]>summary{margin-bottom:10px}"
".chips a.chip{text-decoration:none;color:#9fb3c8}.chips a.chip:hover{border-color:#2ecc71;color:#dfe3ea}"
".relayrow{display:flex;align-items:center;gap:10px;padding:10px 0;border-bottom:1px solid #232a36}"
".relayrow:last-child{border-bottom:0;padding-bottom:0}"
".relayrow .rname{font-weight:600;color:#dfe3ea}"
".relayrow .rstate{margin-left:auto}"
".relayrow form{margin:0}.relayrow button{padding:7px 12px;font-size:12.5px}"
".pair{border:1px solid #232a36;border-radius:10px;padding:10px 12px;margin:0 0 10px;background:#12161e}"
".pairtitle{font-size:12.5px;font-weight:600;color:#8fe3ac;margin:0 0 8px;letter-spacing:.4px;text-transform:uppercase}"
".grid.two{grid-template-columns:repeat(2,minmax(0,1fr))}"
"@media(max-width:600px){.grid.two{grid-template-columns:1fr}}";

static size_t web_setting_field(char * buf, size_t o, size_t cap, int idx)
{
    if(idx < 0 || idx >= S_COUNT) return o;
    setting_t * st = &settings[idx];
    if(st->kind == 0) {
        o = ap(buf, o, cap, "<label class='check'><input type='checkbox' name='%s' value='1'%s>"
            "<span class='t'>%s<small>%s</small></span></label>",
            st->key, st->val ? " checked" : "", st->label, st->hint);
    } else if(st->kind == 1 || st->kind == 4) {
        char vs[24], mins[24], maxs[24];
        setting_format_value(st->val, st->kind, vs, sizeof vs);
        setting_format_value(st->min, st->kind, mins, sizeof mins);
        setting_format_value(st->max, st->kind, maxs, sizeof maxs);
        o = ap(buf, o, cap, "<label class='field'>%s <span class='key'>%s · %s–%s%s</span>"
            "<input type='number' name='%s' value='%s' min='%s' max='%s' step='%s'>"
            "<small>%s</small></label>",
            st->label, st->key, mins, maxs, st->kind == 4 ? " lx" : "",
            st->key, vs, mins, maxs, st->kind == 4 ? "0.01" : "1", st->hint);
    } else if(st->kind == 2) {
        o = ap(buf, o, cap, "<label class='field'>%s <span class='key'>%s</span>"
            "<select name='%s'>"
            "<option value='0'%s>Приглушити (до «яскравість у сні»)</option>"
            "<option value='1'%s>Вимкнути підсвітку</option></select>"
            "<small>%s</small></label>",
            st->label, st->key, st->key,
            st->val == 0 ? " selected" : "", st->val == 1 ? " selected" : "", st->hint);
    } else if(st->kind == 3) {
        char ts[8];
        setting_time_text(st->val, ts, sizeof ts);
        o = ap(buf, o, cap, "<label class='field'>%s <span class='key'>%s</span>"
            "<input type='time' name='%s' value='%s'><small>%s</small></label>",
            st->label, st->key, st->key, ts, st->hint);
    }
    return o;
}

static size_t web_setting_fields(char * buf, size_t o, size_t cap, const int * idxs, int n)
{
    for(int i = 0; i < n; i++) o = web_setting_field(buf, o, cap, idxs[i]);
    return o;
}

static size_t web_section_open(char * buf, size_t o, size_t cap, const char * title, const char * desc)
{
    return ap(buf, o, cap, "<section class='card'><h2>%s</h2><p class='desc'>%s</p><div class='grid'>", title, desc);
}
static size_t web_section_close(char * buf, size_t o, size_t cap)
{
    return ap(buf, o, cap, "</div></section>");
}

static size_t web_ent_field(char * buf, size_t o, size_t cap, const char * key)
{
    for(int i = 0; i < ENTS_N; i++) {
        if(strcmp(ents[i].key, key) == 0) {
            char esc[160];
            html_escape(ents[i].val, esc, sizeof esc);
            return ap(buf, o, cap, "<label class='field'>%s <span class='key'>%s</span>"
                "<input type='text' name='%s' value='%s' spellcheck='false' autocomplete='off' autocapitalize='off'></label>",
                ents[i].label, ents[i].key, ents[i].key, esc);
        }
    }
    return o;
}

static size_t web_ent_keys(char * buf, size_t o, size_t cap, const char * const * keys, int n)
{
    for(int i = 0; i < n; i++) o = web_ent_field(buf, o, cap, keys[i]);
    return o;
}

static int config_set_theme_mode(int mode);
static int relay_read(int id);
static size_t web_relay_row(char * buf, size_t o, size_t cap, int id)
{
    int on = relay_read(id);
    return ap(buf, o, cap,
        "<div class='relayrow'><span class='rname'>Реле %d</span>"
        "<span class='chip rstate'>Стан <b class='%s'>%s</b></span>"
        "<form method='post' action='/relay'>"
        "<input type='hidden' name='relay' value='%d'><input type='hidden' name='on' value='%d'>"
        "<button type='submit'>%s</button></form></div>",
        id, on ? "on" : "off", on ? "Увімкнено" : "Вимкнено",
        id, on ? 0 : 1, on ? "Вимкнути" : "Увімкнути");
}

static size_t web_light_pair(char * buf, size_t o, size_t cap, int n)
{
    char ke[40], kn[40];
    snprintf(ke, sizeof ke, "home_light_%d_entity", n);
    snprintf(kn, sizeof kn, "home_light_%d_name", n);
    o = ap(buf, o, cap, "<div class='pair'><div class='pairtitle'>Світло %d</div><div class='grid two'>", n);
    o = web_ent_field(buf, o, cap, ke);
    o = web_ent_field(buf, o, cap, kn);
    return ap(buf, o, cap, "</div></div>");
}

/* built-in relays: /sys/class/gpio/KC_CTL1 and KC_CTL2 (active high) */
static int relay_read(int id)
{
    if(id != 1 && id != 2) return 0;
    char path[64];
    snprintf(path, sizeof path, "/sys/class/gpio/KC_CTL%d/value", id);
    FILE * f = fopen(path, "r");
    if(!f) return 0;
    int v = 0;
    if(fscanf(f, "%d", &v) != 1) v = 0;
    fclose(f);
    return v ? 1 : 0;
}
static int relay_write(int id, int on)
{
    if(id != 1 && id != 2) return -1;
    char path[64];
    snprintf(path, sizeof path, "/sys/class/gpio/KC_CTL%d/value", id);
    FILE * f = fopen(path, "w");
    if(!f) return -1;
    fputs(on ? "1" : "0", f);
    if(fclose(f) != 0) return -1;
    return relay_read(id) == (on ? 1 : 0) ? 0 : -1;
}

static size_t web_ent_fields(char * buf, size_t o, size_t cap, int from, int to)
{
    char esc[160];
    for(int i = from; i < to; i++) {
        html_escape(ents[i].val, esc, sizeof esc);
        o = ap(buf, o, cap, "<label class='field'>%s <span class='key'>%s</span>"
            "<input type='text' name='%s' value='%s' spellcheck='false' autocomplete='off' autocapitalize='off'></label>",
            ents[i].label, ents[i].key, ents[i].key, esc);
    }
    return o;
}

static size_t web_page(char * buf, size_t cap)
{
    size_t o = 0;
    o = ap(buf, o, cap, "<!doctype html><html lang='uk'><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>Панель керування MOES TPP05-Z(US) — налаштування</title><style>%s</style></head><body><div class='wrap'>", WEB_CSS);
    o = ap(buf, o, cap, "<h1>Панель керування MOES TPP05-Z(US)</h1><p class='sub'>192.168.5.140 · веб-керування дашбордом · "
        "<a href='/state'>/state (JSON)</a></p>");

    char luxs[24], dists[24];
    if(lux_sm >= 0) snprintf(luxs, sizeof luxs, "%.2f lx", lux_sm); else snprintf(luxs, sizeof luxs, "—");
    if(dist_mm >= 0) snprintf(dists, sizeof dists, "%d мм", dist_mm); else snprintf(dists, sizeof dists, "—");

    char ts[8], te[8];
    setting_time_text(settings[S_ASSIST_START].val, ts, sizeof ts);
    setting_time_text(settings[S_ASSIST_END].val, te, sizeof te);
    int hw_muted = hw_mic_muted();
    const char * st_txt, * st_cls;
    if(!settings[S_ASSIST_ON].val) { st_txt = "вимкнено (асистент)"; st_cls = "off"; }
    else if(hw_muted) { st_txt = "вимкнено (фізичний mute)"; st_cls = "off"; }
    else if(!settings[S_MIC_ON].val) { st_txt = "вимкнено (мікрофон)"; st_cls = "off"; }
    else if(!assistant_schedule_active()) { st_txt = "вимкнено (поза розкладом)"; st_cls = "off"; }
    else { st_txt = "слухає"; st_cls = "on"; }
    char pid[80], pshow[96];
    assistant_pipeline_get(pid, sizeof pid);
    snprintf(pshow, sizeof pshow, "%s", pid[0] ? pid : "за замовчуванням HA");

    o = ap(buf, o, cap,
        "<nav class='tabs' role='tablist' aria-label='Розділи'>"
        "<button type='button' class='tabbtn active' data-tab='overview' role='tab' aria-controls='overview' aria-selected='true'>Огляд</button>"
        "<button type='button' class='tabbtn' data-tab='display' role='tab' aria-controls='display' aria-selected='false'>Екран і датчики</button>"
        "<button type='button' class='tabbtn' data-tab='assistant' role='tab' aria-controls='assistant' aria-selected='false'>Асистент</button>"
        "<button type='button' class='tabbtn' data-tab='home' role='tab' aria-controls='home' aria-selected='false'>Дім</button>"
        "<button type='button' class='tabbtn' data-tab='lights' role='tab' aria-controls='lights' aria-selected='false'>Світло</button>"
        "</nav>");

    /* ===== Overview: live state + relays + network + diagnostics ===== */
    o = ap(buf, o, cap,
        "<div class='tabpane active' id='overview' role='tabpanel'>"
        "<p class='tabintro'>Огляд стану панелі, керування реле, мережеві сервіси та діагностика. Тут лише перегляд — оновіть сторінку, щоб побачити свіжі значення.</p>"
        "<section class='card'><h2>Зараз</h2><div class='stats'>"
        "<span class='pill'>Світло <b>%s</b></span>"
        "<span class='pill'>Відстань <b>%s</b></span>"
        "<span class='pill'>Присутність <b class='%s'>%s</b></span>"
        "<span class='pill'>Яскравість <b>%d / %d</b></span>"
        "<span class='pill'>Екран <b class='%s'>%s</b></span>"
        "<span class='pill'>Тема <b>%s</b></span>"
        "<span class='pill'>Асистент <b class='%s'>%s</b></span>"
        "<span class='pill'>Фізичний mute <b class='%s'>%s</b></span>"
        "</div><p class='desc'>Світло й відстань — з датчиків панелі. Стан асистента враховує розклад, програмні світчі та фізичний перемикач мікрофона. Зміни налаштувань застосовуються приблизно за 5 секунд без перезапуску.</p></section>"
        "<section class='card'><h2>Реле панелі</h2>"
        "<p class='desc'>Два вбудовані реле (KC_CTL1 і KC_CTL2) керуються тут і в Home Assistant як перемикачі «Реле 1» та «Реле 2». Стан зчитується з GPIO.</p>",
        luxs, dists, presence_now ? "on" : "off", presence_now ? "є" : "немає",
        backlight_now, backlight_max, screen_sleeping ? "off" : "on", screen_sleeping ? "сон" : "активний",
        is_dark ? "темна" : "світла",
        st_cls, st_txt, hw_muted ? "off" : "on", hw_muted ? "увімкнено" : "вимкнено");
    o = web_relay_row(buf, o, cap, 1);
    o = web_relay_row(buf, o, cap, 2);
    o = ap(buf, o, cap, "</section>");
    o = ap(buf, o, cap, "<h2 style='font-size:13px;color:#8fe3ac;letter-spacing:.6px;text-transform:uppercase;margin:18px 0 10px'>Мережа</h2>");
    /* wifi card */
    wifi_info_t wi;
    wifi_info_get(&wi);
    char gw[40];
    wifi_default_gw(gw, sizeof gw);
    char sigs[32], es_ssid[160], es_ip[64];
    if(wi.rssi) snprintf(sigs, sizeof sigs, "%d dBm", wi.rssi); else snprintf(sigs, sizeof sigs, "—");
    html_escape(wi.ssid, es_ssid, sizeof es_ssid);
    html_escape(wi.ip, es_ip, sizeof es_ip);
    o = ap(buf, o, cap, "<section class=\"card\"><h2>Wi-Fi</h2><p class=\"desc\">Поточна мережа, резервне підключення та зміна Wi-Fi. Після зміни панель сама повернеться на попередню мережу, якщо нова не підключиться.</p><div class=\"wifirow chips\">"
        "<span class=\"chip\">Мережа <b>%s</b></span>"
        "<span class=\"chip\">IP <b>%s</b></span>"
        "<span class=\"chip\">Шлюз <b>%s</b></span>"
        "<span class=\"chip\">Сигнал <b>%s</b></span>"
        "</div>", es_ssid[0] ? es_ssid : "—", es_ip[0] ? es_ip : "—", gw[0] ? gw : "—", sigs);
    {
        wifi_net_t nets[4];
        int nn = wifi_read_nets("/tuya/data/wpa_0_8.conf", nets, 4);
        for(int i = 0; i < nn; i++) {
            if(strcmp(nets[i].ssid, wi.ssid) == 0) continue;
            char es[160];
            html_escape(nets[i].ssid, es, sizeof es);
            o = ap(buf, o, cap, "<div class=\"wifirow chips\" style=\"margin-top:-6px\"><span class=\"chip\">Резервна мережа <b>%s</b> — повернення, якщо нова не підключиться</span></div>", es);
            break;
        }
    }
    {
        FILE * sf = fopen("/tuya/data/ui/wifi_scan.txt", "r");
        if(sf) {
            char line[300];
            o = ap(buf, o, cap, "<div class=\"scanlist\">");
            int cnt = 0;
            while(fgets(line, sizeof line, sf) && cnt < 24) {
                size_t n = strlen(line);
                while(n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
                char * t1 = strchr(line, '\t');
                if(!t1) continue;
                *t1++ = 0;
                char * t2 = strchr(t1, '\t');
                if(t2) *t2 = 0;
                if(!line[0]) continue;
                char esc[160];
                html_escape(line, esc, sizeof esc);
                o = ap(buf, o, cap, "<span class=\"chip\" data-s=\"%s\"><b>%s</b> %s dBm</span>", esc, esc, t1);
                cnt++;
            }
            fclose(sf);
            o = ap(buf, o, cap, "</div>");
        }
    }
    o = ap(buf, o, cap,
        "<form method=\"post\" action=\"/wifi\" class=\"wifi-form\">"
        "<label class=\"field\">SSID <input type=\"text\" id=\"ssid\" name=\"ssid\" value=\"%s\" spellcheck=\"false\" autocapitalize=\"off\" autocomplete=\"off\"></label>"
        "<label class=\"field\">Пароль <input type=\"password\" name=\"pass\" value=\"\" autocomplete=\"new-password\"></label>"
        "<div class=\"actions\"><button type=\"submit\">Підключити</button></div></form>"
        "<p class=\"warn\">Захист: попередня мережа лишається як резервна з нижчим пріоритетом (wpa_supplicant сам повернеться на неї, якщо нова не підключиться), а якщо панель не отримає IP за ~60–90 с — автоматично відновиться останній робочий конфіг (wpa_0_8.conf.good) і перепідключиться.</p>"
        "<p class=\"sub\" style=\"margin:10px 0 0\"><a href=\"/wifi_scan\">↻ Сканувати мережі</a></p></section>",
        es_ssid[0] ? es_ssid : "");
    /* btproxy card */
    {
        btp_cfg_t bc;
        btp_cfg_load(&bc);
        bool run = btp_running();
        char esc_name[160], esc_area[160], esc_key[200];
        html_escape(bc.name, esc_name, sizeof esc_name);
        html_escape(bc.area, esc_area, sizeof esc_area);
        html_escape(bc.enc, esc_key, sizeof esc_key);
        o = ap(buf, o, cap,
            "<section class=\"card\"><h2>Bluetooth-проксі для Home Assistant</h2><p class=\"desc\">Вбудований Bluetooth панелі як ESPHome BLE proxy для HA: приймає рекламу BLE-датчиків і передає її в Home Assistant.</p>"
            "<div class=\"chips\"><span class=\"chip\">Стан <b>%s</b></span>"
            "<span class=\"chip\">Порт <b>%d</b></span>"
            "<span class=\"chip\">BLE-скан <b>активний</b></span></div>"
            "<form method=\"post\" action=\"/btproxy\" class=\"wifi-form\">"
            "<input type=\"hidden\" name=\"enabled\" value=\"0\"><label class=\"field\"><input type=\"checkbox\" name=\"enabled\" value=\"1\"%s> Увімкнено</label>"
            "<label class=\"field\">Назва <input type=\"text\" name=\"name\" value=\"%s\" spellcheck=\"false\"></label>"
            "<label class=\"field\">Зона (area) <input type=\"text\" name=\"area\" value=\"%s\"></label>"
            "<label class=\"field\">Порт <input type=\"number\" name=\"port\" value=\"%d\" min=\"1025\" max=\"65535\"></label>"
            "<label class=\"field\">Ключ шифрування <input type=\"password\" name=\"enc_key\" value=\"%s\" placeholder=\"не задано — без шифрування\" autocomplete=\"new-password\"></label>"
            "<input type=\"hidden\" name=\"mdns\" value=\"0\"><label class=\"field\"><input type=\"checkbox\" name=\"mdns\" value=\"1\"%s> mDNS (панель без avahi — HA додавати вручну за IP)</label>"
            "<input type=\"hidden\" name=\"avoid_wifi\" value=\"0\"><label class=\"field\"><input type=\"checkbox\" name=\"avoid_wifi\" value=\"1\"%s> Обходити канали Wi-Fi (на 2.4 ГГц)</label>"
            "<div class=\"actions\"><button type=\"submit\">Зберегти і перезапустити</button></div></form>"
            "<p class=\"sub\" style=\"margin:10px 0 0\">HA → Налаштування → Пристрої та служби → Додати інтеграцію → ESPHome → %s : %d%s. "
            "Сканування BLE працює через вбудований Realtek hci0 (BlueZ), пам'яті ~5 МБ.</p></section>",
            run ? "працює" : "зупинено", bc.port,
            bc.enabled ? " checked" : "",
            esc_name, esc_area, bc.port, esc_key,
            bc.mdns ? " checked" : "",
            bc.avoid_wifi ? " checked" : "",
            es_ip[0] ? es_ip : "192.168.5.140", bc.port,
            bc.enc[0] ? ", ключ шифрування — як у полі вище" : ", без шифрування");
    }
    /* zigbee card (radio flashed with NCP firmware, UART->TCP bridge) */
    {
        bool up = zb_bridge_up();
        o = ap(buf, o, cap,
            "<section class=\"card\"><h2>Zigbee — координатор (NCP)</h2><p class=\"desc\">Радіо EFR32MG21 перепрошито в EmberZNet NCP; панель віддає його через UART→TCP на порт 6638 для ZHA або Zigbee2MQTT.</p>"
            "<div class=\"chips\"><span class=\"chip\">Радіо <b>EFR32MG21</b></span>"
            "<span class=\"chip\">Прошивка <b>EmberZNet 9.1.2 · EZSP v19</b></span>"
            "<span class=\"chip\">UART→TCP <b>:6638</b></span>"
            "<span class=\"chip\">Міст <b>%s</b></span></div>"
            "<p class=\"sub\" style=\"margin:6px 0 0\">ZHA: радіо <b>EZSP</b>, шлях <b>socket://%s:6638</b>. "
            "Zigbee2MQTT: <b>serial.adapter: ember</b>, <b>port: tcp://%s:6638</b> (свіжий bellows/zigpy — EZSP v19).</p>"
            "<form method=\"post\" action=\"/zb_restart\"><div class=\"actions\"><button type=\"submit\">Перезапустити міст</button></div></form>"
            "<p class=\"sub\" style=\"margin:6px 0 0\">⚠ Перепрошивка радіо (bootloader/GPIO) — з інструкції; стоковий дамп і .gbl збережено у бекапах.</p></section>",
            up ? "працює" : "зупинено", es_ip[0] ? es_ip : "192.168.5.140", es_ip[0] ? es_ip : "192.168.5.140");
    }


    o = ap(buf, o, cap,
        "<section class='card'><h2>Діагностика</h2><div class='chips'>"
        "<a class='chip' href='/state'>/state (JSON)</a>"
        "<a class='chip' href='/api/settings'>/api/settings (JSON)</a>"
        "<a class='chip' href='/wifi_scan'>Сканувати Wi-Fi</a></div>"
        "<p class='desc'>Панель: <b>192.168.5.140:8080</b>. Файли: <b>/tuya/data/ui/settings.ini</b> і <b>/tuya/data/ui/entities.ini</b>. Зміни з веб-панелі застосовуються приблизно за 5 секунд.</p></section>"
        "</div>");

    /* ===== Settings form: Display + Assistant ===== */
    o = ap(buf, o, cap,
        "<form method='post' action='/settings'>"
        "<div class='tabpane' id='display' role='tabpanel'>"
        "<p class='tabintro'>Налаштування екрана, датчиків, теми, скрінсейвера й фону. Значення зберігаються в <b>settings.ini</b> і застосовуються приблизно за 5 секунд без перезапуску.</p>");
    {
        const int g_auto[] = {S_AUTO_BRIGHT, S_BRIGHT_MIN, S_BRIGHT_MAX, S_LUX_BRIGHT_MAX};
        o = web_section_open(buf, o, cap, "Автояскравість",
            "Яскравість екрана за датчиком світла: мінімум і максимум підсвітки та рівень lux, за якого досягається максимум.");
        o = web_setting_fields(buf, o, cap, g_auto, 4);
        o = web_section_close(buf, o, cap);
    }
    {
        const int g_pres[] = {S_PRES_ON, S_PRES_ACTION, S_PRES_DIM, S_PRES_TIMEOUT, S_PRES_DIST};
        o = web_section_open(buf, o, cap, "Присутність і сон",
            "Що робити, коли в кімнаті нікого немає довше таймауту: приглушити або вимкнути екран. Відстань визначається датчиком присутності.");
        o = web_setting_fields(buf, o, cap, g_pres, 5);
        o = web_section_close(buf, o, cap);
    }
    {
        const int g_theme[] = {S_LUX_THEME, S_LUX_THRESH};
        o = web_section_open(buf, o, cap, "Тема",
            "Автотематика: темна тема вмикається, коли освітленість нижча за поріг. Додатково можна зафіксувати світлу, темну або авто.");
        o = web_setting_fields(buf, o, cap, g_theme, 2);
        o = ap(buf, o, cap,
            "<label class='field'>Режим теми <span class='key'>theme_mode</span>"
            "<select name='theme_mode'>"
            "<option value='auto'%s>Авто (за розкладом і датчиком)</option>"
            "<option value='light'%s>Світла</option>"
            "<option value='dark'%s>Темна</option></select>"
            "<small>Фіксований режим або автоматичний вибір</small></label>",
            theme_mode == 0 ? " selected" : "", theme_mode == 1 ? " selected" : "", theme_mode == 2 ? " selected" : "");
        o = web_section_close(buf, o, cap);
    }
    {
        const int g_ss[] = {S_SCREENSAVER, S_SS_LUX, S_SS_LUX_MIN, S_SS_LUX_MAX, S_SS_BRIGHT_MIN, S_SS_BRIGHT_MAX};
        o = web_section_open(buf, o, cap, "Скрінсейвер",
            "Коли екран спить: приглушений фон і годинник по центру. Підсвітка скрінсейвера може залежати від освітленості між нижнім і верхнім порогом.");
        o = web_setting_fields(buf, o, cap, g_ss, 6);
        o = web_section_close(buf, o, cap);
    }
    {
        const int g_weather[] = {S_WEATHER};
        o = web_section_open(buf, o, cap, "Погода на скрінсейвері",
            "Іконка, температура й опис стану внизу екрана скрінсейвера. Сутність погоди задається нижче і зберігається в entities.ini.");
        o = web_setting_fields(buf, o, cap, g_weather, 1);
        char esc_we[160];
        html_escape(ENT("weather_entity"), esc_we, sizeof esc_we);
        o = ap(buf, o, cap,
            "<label class='field'>Погода — сутність HA <span class='key'>weather_entity</span>"
            "<input type='text' name='weather_entity' value='%s' placeholder='weather.home' spellcheck='false' autocomplete='off' autocapitalize='off'>"
            "<small>сутність типу weather.* для скрінсейвера</small></label>", esc_we);
        o = web_section_close(buf, o, cap);
    }
    {
        const int g_return[] = {S_OVERLAY_RETURN_SEC, S_OVERLAY_HOLD_DIST};
        o = web_section_open(buf, o, cap, "Вікна: час повернення й утримання",
            "Час повернення — скільки секунд відкрите вікно, перш ніж повернутися на попередній екран (0 — не повертати автоматично). Утримання — поки датчик присутності бачить людину ближче заданої відстані, вікно не закривається (0 — вимкнено).");
        o = web_setting_fields(buf, o, cap, g_return, 2);
        o = web_section_close(buf, o, cap);
    }
    {
        const int g_surf[] = {S_BG_OPA_DARK, S_BG_OPA_LIGHT, S_CARD_OPA_DARK, S_CARD_OPA_LIGHT};
        o = web_section_open(buf, o, cap, "Фон і прозорість вікон",
            "Фон — непрозорість фонового зображення. Вікна — прозорість карток, панелей і кнопок на головному екрані, сторінках «Дім», «Світло» та оверлеях. Окремо для темної й світлої теми.");
        o = web_setting_fields(buf, o, cap, g_surf, 4);
        o = web_section_close(buf, o, cap);
    }
    o = ap(buf, o, cap, "<div class='actions'><button type='submit'>Зберегти налаштування</button></div></div>");

    o = ap(buf, o, cap,
        "<div class='tabpane' id='assistant' role='tabpanel'>"
        "<p class='tabintro'>Локальний голосовий асистент: wake word «Алекса» → Home Assistant Assist → відповідь. Асистент слухає лише коли увімкнені обидва світчі, час у межах розкладу і фізичний перемикач мікрофона не в mute.</p>");
    {
        const int g_asst[] = {S_ASSIST_ON, S_MIC_ON, S_ASSIST_START, S_ASSIST_END};
        o = ap(buf, o, cap,
            "<section class='card'><h2>Режим і розклад</h2>"
            "<p class='desc'>Розклад задається за київським часом. Якщо фізичний mute увімкнено, асистент не слухає й не записує звук, навіть коли програмні світчі активні.</p>"
            "<div class='chips'><span class='chip'>Зараз <b class='%s'>%s</b></span>"
            "<span class='chip'>Розклад <b>%s–%s</b> · Київ</span>"
            "<span class='chip'>Pipeline <b>%s</b></span>"
            "<span class='chip'>Фізичний mute <b class='%s'>%s</b></span></div><div class='grid'>",
            st_cls, st_txt, ts, te, pshow,
            hw_muted ? "off" : "on", hw_muted ? "увімкнено" : "вимкнено");
        o = web_setting_fields(buf, o, cap, g_asst, 4);
        o = web_section_close(buf, o, cap);
    }
    {
        const int g_audio[] = {S_WAKE_THRESH, S_MIC_GAIN, S_VOLUME};
        o = web_section_open(buf, o, cap, "Розпізнавання і звук",
            "Поріг wake word: вище — менше хибних спрацювань, але треба чіткіше казати «Алекса». Чутливість мікрофона — підсилення ADC. Гучність впливає на TTS і звуковий сигнал активації.");
        o = web_setting_fields(buf, o, cap, g_audio, 3);
        o = web_section_close(buf, o, cap);
    }
    o = ap(buf, o, cap, "<div class='actions'><button type='submit'>Зберегти налаштування</button></div></div></form>");

    /* ===== Entities form: Home + Lights ===== */
    o = ap(buf, o, cap,
        "<form method='post' action='/save'>"
        "<div class='tabpane' id='home' role='tabpanel'>"
        "<p class='tabintro'>Сутності Home Assistant, з яких дашборд «Дім» бере дані. Зміни зберігаються в <b>entities.ini</b> і застосовуються приблизно за 5 секунд. Технічні групи згорнуті, щоб не заважали.</p>");
    {
        static const char * const k_wc[] = {"home_weather", "home_climate", "home_climate_label"};
        static const char * const k_tv[] = {"home_tv", "home_ha_version", "home_ha_update"};
        static const char * const k_en[] = {"home_consumption", "home_energy_today", "home_grid"};
        o = web_section_open(buf, o, cap, "Погода і клімат",
            "Сутність погоди, сутність клімату та підпис над блоком температур (наприклад «Радіатор»).");
        o = web_ent_keys(buf, o, cap, k_wc, 3);
        o = web_section_close(buf, o, cap);
        o = web_section_open(buf, o, cap, "ТВ і статус Home Assistant",
            "Сутність телевізора, версія HA та сутність індикатора оновлення HA.");
        o = web_ent_keys(buf, o, cap, k_tv, 3);
        o = web_section_close(buf, o, cap);
        o = web_section_open(buf, o, cap, "Енергія",
            "Поточна потужність будинку, лічильник енергії за день і датчик відсутності міської мережі (binary_sensor: off → червона іконка).");
        o = web_ent_keys(buf, o, cap, k_en, 3);
        o = web_section_close(buf, o, cap);
    }
    for(int g = 0; g < 4; g++) {
        o = ap(buf, o, cap, "<details class='card group'><summary>%s</summary><div class='grid'>", ENT_GROUP_NAME[g]);
        o = web_ent_fields(buf, o, cap, ENT_GROUP_START[g], ENT_GROUP_START[g + 1]);
        o = ap(buf, o, cap, "</div></details>");
    }
    o = ap(buf, o, cap, "<div class='actions'><button type='submit'>Зберегти сутності</button></div></div>");

    o = ap(buf, o, cap,
        "<div class='tabpane' id='lights' role='tabpanel'>"
        "<p class='tabintro'>Світла для домашнього списку та назви карток сторінки «Світло». Назви застосовуються без перезапуску; порожня назва повертає стандартну.</p>"
        "<section class='card'><h2>Домашній список світла — 12</h2>"
        "<p class='desc'>Для кожного світила — сутність HA (наприклад <b>light.*</b>) і назва в списку «Дім → Світло».</p>");
    for(int n = 1; n <= HOUSE_N_LIGHTS; n++) o = web_light_pair(buf, o, cap, n);
    o = ap(buf, o, cap, "</section>");
    {
        static const char * const k_names[] = {
            "light_corridor_name", "light_corridor_foot_name", "light_outdoor_name",
            "light_garage_name", "light_saray_1_name", "light_saray_2_name",
            "light_kukhnia_name", "light_cell_name", "light_work_zone_name",
            "light_main_living_name", "light_garderobna_name", "light_bedroom_top_name",
            "light_bedroom_table_name", "light_bed_name", "light_bed_left_name",
            "light_bed_right_name", "light_office_name", "light_serverna_top_name",
            "light_serverna_led_name", "light_bathroom_main_name", "light_bathroom_mirror_name"
        };
        o = web_section_open(buf, o, cap, "Сторінка «Світло» — назви — 21",
            "Підписи карток на сторінці «Світло» (Коридор, Кухня, Вітальня, Спальня, Кабінет, Ванна). Назви зберігаються в <b>entities.ini</b>.");
        o = web_ent_keys(buf, o, cap, k_names, 21);
        o = web_section_close(buf, o, cap);
    }
    o = ap(buf, o, cap, "<div class='actions'><button type='submit'>Зберегти світло</button></div></div></form>");

    o = ap(buf, o, cap,
        "<p class='foot'>entities.ini · settings.ini — /tuya/data/ui · зміни застосовуються за ~5 с</p>"
        "<script>(function(){var tabs=Array.prototype.slice.call(document.querySelectorAll('.tabbtn'));"
        "var panes=Array.prototype.slice.call(document.querySelectorAll('.tabpane'));var cur='overview';"
        "function show(id,save){var ok=false;panes.forEach(function(p){if(p.id===id)ok=true;});if(!ok)id='overview';"
        "tabs.forEach(function(b){var on=b.getAttribute('data-tab')===id;b.classList.toggle('active',on);b.setAttribute('aria-selected',on?'true':'false');});"
        "panes.forEach(function(p){p.classList.toggle('active',p.id===id);});cur=id;"
        "if(save){try{localStorage.setItem('tpp05_tab',id);}catch(e){}}"
        "if(history.replaceState)history.replaceState(null,'','#'+id);}"
        "tabs.forEach(function(b){b.addEventListener('click',function(){show(b.getAttribute('data-tab'),true);});});"
        "document.querySelectorAll('form').forEach(function(f){f.addEventListener('submit',function(){try{localStorage.setItem('tpp05_tab',cur);}catch(e){}});});"
        "var h=(location.hash||'').replace('#','');var s='';try{s=localStorage.getItem('tpp05_tab')||'';}catch(e){}"
        "show(h||s||'overview',false);"
        "document.querySelectorAll('.scanlist .chip').forEach(function(e){e.onclick=function(){var s=document.getElementById('ssid');if(s)s.value=e.getAttribute('data-s');};});"
        "})();</script></div></body></html>");
    return o;
}

static int web_save(const char * body, size_t blen)
{
    FILE * f = fopen(ENT_FILE ".tmp", "w");
    if(!f) return -1;
    char * copy = (char *)malloc(blen + 1);
    if(!copy) { fclose(f); return -1; }
    memcpy(copy, body, blen); copy[blen] = 0;
    int changed = 0, lines = 0, has_weather = 0;
    char * q = copy;
    while(q && *q) {
        char * amp = strchr(q, '&');
        if(amp) *amp = 0;
        char * eq = strchr(q, '=');
        if(eq) {
            *eq = 0;
            char key[64], val[128];
            url_decode(q, key, sizeof key);
            url_decode(eq + 1, val, sizeof val);
            char * v = val; while(*v == ' ') v++;
            size_t vl = strlen(v); while(vl && v[vl - 1] == ' ') v[--vl] = 0;
            if(ent_find(key)) {
                if(strcmp(key, "weather_entity") == 0) has_weather = 1;
                if(v[0]) { fprintf(f, "%s=%s\n", key, v); lines++; }
                changed = 1;
            }
        }
        q = amp ? amp + 1 : NULL;
    }
    if(!has_weather) {
        /* weather entity is edited in the settings form -> keep its current value */
        const char * we = ENT("weather_entity");
        if(we && we[0]) { fprintf(f, "weather_entity=%s\n", we); lines++; }
    }
    free(copy);
    fclose(f);
    if(!changed) { remove(ENT_FILE ".tmp"); return 0; }
    chmod(ENT_FILE ".tmp", 0600);
    if(rename(ENT_FILE ".tmp", ENT_FILE) != 0) { remove(ENT_FILE ".tmp"); return -1; }
    return lines > 0 ? 1 : 2;
}

static int settings_index(const char * key)
{
    for(int i = 0; i < S_COUNT; i++) if(strcmp(settings[i].key, key) == 0) return i;
    return -1;
}

static int web_save_settings(const char * body, size_t blen)
{
    /* unchecked checkboxes are absent from the POST body -> 0 */
    for(int i = 0; i < S_COUNT; i++) if(settings[i].kind == 0) settings[i].val = 0;
    char * copy = (char *)malloc(blen + 1);
    if(!copy) return -1;
    memcpy(copy, body, blen); copy[blen] = 0;
    int changed = 0, has_went = 0, theme_changed = 0;
    char went[96] = "";
    char * q = copy;
    while(q && *q) {
        char * amp = strchr(q, '&');
        if(amp) *amp = 0;
        char * eq = strchr(q, '=');
        if(eq) {
            *eq = 0;
            char key[64], val[96];
            url_decode(q, key, sizeof key);
            url_decode(eq + 1, val, sizeof val);
            if(strcmp(key, "weather_entity") == 0) {
                char * wv = val; while(*wv == ' ') wv++;
                size_t wl = strlen(wv); while(wl && wv[wl - 1] == ' ') wv[--wl] = 0;
                if(wv[0]) { snprintf(went, sizeof went, "%s", wv); has_went = 1; }
            } else if(strcmp(key, "theme_mode") == 0) {
                int m = strcmp(val, "light") == 0 ? 1 : (strcmp(val, "dark") == 0 ? 2 : (strcmp(val, "auto") == 0 ? 0 : -1));
                if(m >= 0) { theme_mode = m; config_set_theme_mode(m); web_theme_mode_dirty = 1; theme_changed = 1; }
            } else {
                int idx = settings_index(key);
                if(idx >= 0) {
                    int v = setting_parse_value(&settings[idx], val);
                    if(v >= 0) {
                        if(v < settings[idx].min) v = settings[idx].min;
                        if(v > settings[idx].max) v = settings[idx].max;
                        settings[idx].val = v;
                        changed = 1;
                    }
                }
            }
        }
        q = amp ? amp + 1 : NULL;
    }
    int ent_changed = 0;
    if(has_went) {
        ents_file_set("weather_entity", went);
        ent_t * we = ent_find("weather_entity");
        if(we) snprintf(we->val, sizeof we->val, "%s", went);
        ents_dirty = 1;
        ent_changed = 1;
    }
    free(copy);
    settings_normalize_lux();
    if(!changed && !ent_changed && !theme_changed) return 0;
    FILE * f = fopen(SETTINGS_FILE ".tmp", "w");
    if(!f) return -1;
    settings_write_file(f);
    fclose(f);
    chmod(SETTINGS_FILE ".tmp", 0600);
    rename(SETTINGS_FILE ".tmp", SETTINGS_FILE);
    settings_dirty = 1;
    return 1;
}

static void wifi_scan_run(void)
{
    FILE * f = popen("/usr/sbin/wpa_cli -i wlan0 scan >/dev/null 2>&1; sleep 1; /usr/sbin/wpa_cli -i wlan0 scan_results 2>/dev/null", "r");
    if(!f) return;
    FILE * o = fopen("/tuya/data/ui/wifi_scan.txt", "w");
    char seen[24][40];
    int nseen = 0, first = 1;
    char line[512];
    while(fgets(line, sizeof line, f)) {
        if(first) { first = 0; if(strstr(line, "bssid")) continue; }
        size_t n = strlen(line);
        while(n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        /* bssid \t freq \t signal \t flags \t ssid */
        char * p1 = strchr(line, '\t'); if(!p1) continue; *p1++ = 0;
        char * p2 = strchr(p1, '\t'); if(!p2) continue; *p2++ = 0;
        char * p3 = strchr(p2, '\t'); if(!p3) continue; *p3++ = 0;
        char * ssid = strchr(p3, '\t'); if(!ssid) continue; ssid++;
        if(!ssid[0]) continue;
        int dup = 0;
        for(int i = 0; i < nseen; i++) if(strcmp(seen[i], ssid) == 0) { dup = 1; break; }
        if(dup) continue;
        if(nseen >= 24) continue;
        snprintf(seen[nseen++], sizeof seen[0], "%.39s", ssid);
        const char * sec = strstr(p3, "WPA3") ? "WPA3" : strstr(p3, "WPA2") ? "WPA2" : strstr(p3, "WPA") ? "WPA" : "відкрита";
        if(o) fprintf(o, "%s\t%s\t%s\n", ssid, p2, sec);
    }
    if(o) fclose(o);
    pclose(f);
}

static int wifi_read_nets(const char * path, wifi_net_t * out, int maxn)
{
    FILE * f = fopen(path, "r");
    if(!f) return 0;
    char line[256];
    int in = 0, n = 0;
    wifi_net_t cur;
    memset(&cur, 0, sizeof cur);
    while(fgets(line, sizeof line, f)) {
        if(!in) {
            if(strstr(line, "network=")) { in = 1; memset(&cur, 0, sizeof cur); strncpy(cur.block, line, sizeof cur.block - 1); }
            else if(n < maxn && (strstr(line, "ssid=") || strstr(line, "psk=") || strstr(line, "key_mgmt="))) {
                /* tuya's original single-block wpa conf without network={ wrapper */
                in = 1; memset(&cur, 0, sizeof cur);
                strncpy(cur.block, line, sizeof cur.block - 1);
            }
            if(!in) continue;
            line[0] = 0;
        }
        if(in) {
            size_t l = strlen(cur.block);
            if(l < sizeof cur.block - 2) strncat(cur.block, line, sizeof cur.block - l - 1);
            if(in && cur.block[0] && !strstr(cur.block, "network=")) {
                /* wrapped: add closing brace when we synthesize it below */
            }
            char * sp = strstr(line, "ssid=\"");
            if(sp && !cur.ssid[0]) {
                sp += 6; char * e = strchr(sp, '"');
                if(e) { size_t k = (size_t)(e - sp); if(k > 63) k = 63; memcpy(cur.ssid, sp, k); cur.ssid[k] = 0; }
            }
            if(strchr(line, '}')) {
                in = 0;
                if(!strstr(cur.block, "network=")) {
                    /* synthesized from bare tuya lines: wrap */
                    char tmp[768];
                    snprintf(tmp, sizeof tmp, "network={\n%s}\n", cur.block);
                    memcpy(cur.block, tmp, sizeof cur.block);
                }
                if(n < maxn) out[n++] = cur;
            }
        }
    }
    if(in && cur.ssid[0] && n < maxn) { if(!strstr(cur.block, "network=")) { char tmp[768]; snprintf(tmp, sizeof tmp, "network={\n%s}\n", cur.block); memcpy(cur.block, tmp, sizeof cur.block); } out[n++] = cur; }
    fclose(f);
    return n;
}

static void web_wifi_save(const char * body, size_t blen)
{
    char ssid[72] = "", pass[80] = "";
    char * copy = (char *)malloc(blen + 32);
    if(!copy) return;
    memcpy(copy, body, blen);
    copy[blen] = 0;
    char * q = copy;
    while(q && *q) {
        char * amp = strchr(q, '&');
        if(amp) *amp = 0;
        char * eq = strchr(q, '=');
        if(eq) {
            *eq = 0;
            char k[24], v[128];
            url_decode(q, k, sizeof k);
            url_decode(eq + 1, v, sizeof v);
            if(strcmp(k, "ssid") == 0) snprintf(ssid, sizeof ssid, "%s", v);
            else if(strcmp(k, "pass") == 0) snprintf(pass, sizeof pass, "%s", v);
        }
        q = amp ? amp + 1 : NULL;
    }
    free(copy);
    for(char * c = ssid; *c; c++) if(*c == '"' || *c == '\n' || *c == '\r') *c = ' ';
    for(char * c = pass; *c; c++) if(*c == '"' || *c == '\n' || *c == '\r') *c = ' ';
    if(!ssid[0]) return;

    const char * CONF = "/tuya/data/wpa_0_8.conf";
    wifi_net_t nets[4];
    int nn = wifi_read_nets(CONF, nets, 4);
    /* only a config that is currently working may become the known-good fallback */
    if(wifi_iface_up()) system("cp /tuya/data/wpa_0_8.conf /tuya/data/wpa_0_8.conf.good 2>/dev/null");
    system("cp /tuya/data/wpa_0_8.conf /tuya/data/wpa_0_8.conf.bak 2>/dev/null");

    FILE * f = fopen(CONF, "w");
    if(!f) return;
    fprintf(f, "ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\n");
    fprintf(f, "network={\n\tscan_ssid=1\n\tssid=\"%s\"\n", ssid);
    if(pass[0]) fprintf(f, "\tpsk=\"%s\"\n", pass);
    else fprintf(f, "\tkey_mgmt=NONE\n");
    fprintf(f, "\tpriority=10\n}\n");
    /* keep the previous network(s) as lower-priority fallback, so wpa_supplicant
       falls back on its own when the new SSID/password does not associate */
    for(int i = 0; i < nn; i++) {
        if(strcmp(nets[i].ssid, ssid) == 0) continue;
        char * pr = strstr(nets[i].block, "priority=");
        if(pr) {
            pr[9] = '1';
            if(pr[10] >= '0' && pr[10] <= '9') memmove(pr + 10, pr + 11, strlen(pr + 11) + 1);
        }
        fputs(nets[i].block, f);
        if(nets[i].block[strlen(nets[i].block) - 1] != '\n') fputc('\n', f);
    }
    fclose(f);
    chmod(CONF, 0600);

    /* apply after the HTTP response went out; 50 s later: if the panel is not
       associated + has no IP, restore the known-good config and reconnect */
    system("(sleep 2; /usr/sbin/wpa_cli -i wlan0 reconfigure >/dev/null 2>&1; sleep 5; killall udhcpc 2>/dev/null; udhcpc -b -t 8 -i wlan0 >/dev/null 2>&1; sleep 50; "
           "if ! /usr/sbin/wpa_cli -i wlan0 status 2>/dev/null | grep -q wpa_state=COMPLETED || ! ip -4 addr show wlan0 2>/dev/null | grep -q 'inet '; then "
           "cp /tuya/data/wpa_0_8.conf.good /tuya/data/wpa_0_8.conf 2>/dev/null; /usr/sbin/wpa_cli -i wlan0 reconfigure >/dev/null 2>&1; sleep 5; killall udhcpc 2>/dev/null; udhcpc -b -t 8 -i wlan0 >/dev/null 2>&1; fi) >/dev/null 2>&1 &");
}

#define BTP_CONF "/tuya/data/ui/btproxy.conf"

static void btp_cfg_load(btp_cfg_t * c)
{
    memset(c, 0, sizeof *c);
    c->port = 6053; c->avoid_wifi = 1;
    snprintf(c->name, sizeof c->name, "tpp05-panel");
    FILE * f = fopen(BTP_CONF, "r");
    if(!f) return;
    char line[256];
    while(fgets(line, sizeof line, f)) {
        char * nl = strchr(line, '\n'); if(nl) *nl = 0;
        char * nl2 = strchr(line, '\r'); if(nl2) *nl2 = 0;
        char * eq = strchr(line, '=');
        if(!eq) continue;
        *eq++ = 0;
        if(strcmp(line, "enabled") == 0) c->enabled = atoi(eq);
        else if(strcmp(line, "mdns") == 0) c->mdns = atoi(eq);
        else if(strcmp(line, "avoid_wifi") == 0) c->avoid_wifi = atoi(eq);
        else if(strcmp(line, "port") == 0) { int v = atoi(eq); if(v > 1024 && v < 65536) c->port = v; }
        else if(strcmp(line, "name") == 0) snprintf(c->name, sizeof c->name, "%.39s", eq);
        else if(strcmp(line, "area") == 0) snprintf(c->area, sizeof c->area, "%.39s", eq);
        else if(strcmp(line, "enc_key") == 0) snprintf(c->enc, sizeof c->enc, "%.79s", eq);
    }
    fclose(f);
}

static bool btp_running(void)
{
    FILE * f = popen("pidof btproxy 2>/dev/null", "r");
    if(!f) return false;
    char b[64] = {0};
    bool r = fgets(b, sizeof b, f) && b[0];
    pclose(f);
    return r;
}

static bool zb_bridge_up(void)
{
    FILE * f = popen("netstat -lnt 2>/dev/null | grep -q ':6638 '", "r");
    if(!f) return false;
    int rc = pclose(f);
    return rc == 0;
}

static void web_btp_save(const char * body, size_t blen)
{
    btp_cfg_t c;
    btp_cfg_load(&c);
    c.enabled = 0; c.mdns = 0; c.avoid_wifi = 0;
    char * copy = (char *)malloc(blen + 32);
    if(!copy) return;
    memcpy(copy, body, blen); copy[blen] = 0;
    char * q = copy;
    while(q && *q) {
        char * amp = strchr(q, '&'); if(amp) *amp = 0;
        char * eq = strchr(q, '=');
        if(eq) {
            *eq = 0;
            char k[24], v[128];
            url_decode(q, k, sizeof k);
            url_decode(eq + 1, v, sizeof v);
            if(strcmp(k, "enabled") == 0) c.enabled = atoi(v);
            else if(strcmp(k, "mdns") == 0) c.mdns = atoi(v);
            else if(strcmp(k, "avoid_wifi") == 0) c.avoid_wifi = atoi(v);
            else if(strcmp(k, "port") == 0) { int p = atoi(v); if(p > 1024 && p < 65536) c.port = p; }
            else if(strcmp(k, "name") == 0) snprintf(c.name, sizeof c.name, "%s", v);
            else if(strcmp(k, "area") == 0) snprintf(c.area, sizeof c.area, "%s", v);
            else if(strcmp(k, "enc_key") == 0) snprintf(c.enc, sizeof c.enc, "%s", v);
        }
        q = amp ? amp + 1 : NULL;
    }
    free(copy);
    char * fields[] = {c.name, c.area, c.enc};
    for(int i = 0; i < 3; i++)
        for(char * ch = fields[i]; *ch; ch++)
            if(*ch == '\n' || *ch == '\r' || *ch == '"' || *ch == '\'' || *ch == '$' || *ch == '`' || *ch == '\\') *ch = ' ';
    FILE * f = fopen(BTP_CONF, "w");
    if(!f) return;
    fprintf(f, "enabled=%d\nname=%s\narea=%s\nport=%d\nmdns=%d\navoid_wifi=%d\nenc_key=%s\n",
            c.enabled ? 1 : 0, c.name[0] ? c.name : "tpp05-panel", c.area, c.port, c.mdns ? 1 : 0,
            c.avoid_wifi ? 1 : 0, c.enc);
    fclose(f);
    chmod(BTP_CONF, 0600);
    system("/tuya/data/bin/btproxy_ctl.sh restart >/dev/null 2>&1 &");
}

static void web_respond(int c, int code, const char * ctype, const char * body, size_t blen)
{
    char hdr[256];
    int hl = snprintf(hdr, sizeof hdr,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n",
        code, code == 200 ? "OK" : (code == 303 ? "See Other" : "Not Found"), ctype, blen);
    send(c, hdr, (size_t)hl, 0);
    if(blen) send(c, body, blen, 0);
}

static void web_redirect(int c, const char * to)
{
    char hdr[256];
    int hl = snprintf(hdr, sizeof hdr,
        "HTTP/1.1 303 See Other\r\nLocation: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", to);
    send(c, hdr, (size_t)hl, 0);
}


static void json_escape(const char * src, char * dst, size_t cap)
{
    size_t o = 0;
    if(cap) dst[0] = 0;
    for(const unsigned char * p = (const unsigned char *)src; p && *p && o + 8 < cap; p++) {
        if(*p == '"' || *p == '\\') { dst[o++] = '\\'; dst[o++] = (char)*p; }
        else if(*p == '\n') { dst[o++] = '\\'; dst[o++] = 'n'; }
        else if(*p == '\r') { dst[o++] = '\\'; dst[o++] = 'r'; }
        else if(*p == '\t') { dst[o++] = '\\'; dst[o++] = 't'; }
        else if(*p < 0x20) { o += (size_t)snprintf(dst + o, cap - o, "\\u%04x", *p); }
        else dst[o++] = (char)*p;
    }
    if(cap) dst[o] = 0;
}

static int config_set_theme_mode(int mode)
{
    const char * want = mode == 1 ? "light" : (mode == 2 ? "dark" : "auto");
    FILE * in = fopen(UI_CONFIG, "r");
    if(!in) return -1;
    FILE * out = fopen(UI_CONFIG ".tmp", "w");
    if(!out) { fclose(in); return -1; }
    char line[1024]; int found = 0;
    while(fgets(line, sizeof line, in)) {
        if(strncmp(line, "theme_mode=", 11) == 0) { fprintf(out, "theme_mode=%s\n", want); found = 1; }
        else fputs(line, out);
    }
    if(!found) fprintf(out, "theme_mode=%s\n", want);
    fclose(in); fclose(out);
    chmod(UI_CONFIG ".tmp", 0600);
    if(rename(UI_CONFIG ".tmp", UI_CONFIG) != 0) { remove(UI_CONFIG ".tmp"); return -1; }
    return 0;
}

/* partial update: only keys present in the POST body are changed (unlike the HTML form) */
static int web_save_settings_partial(const char * body, size_t blen)
{
    char * copy = (char *)malloc(blen + 1);
    if(!copy) return -1;
    memcpy(copy, body, blen); copy[blen] = 0;
    int changed = 0, ent_changed = 0, theme_changed = 0;
    char went[96] = ""; int has_went = 0;
    char * q = copy;
    while(q && *q) {
        char * amp = strchr(q, '&');
        if(amp) *amp = 0;
        char * eq = strchr(q, '=');
        if(eq) {
            *eq = 0;
            char key[64], val[128];
            url_decode(q, key, sizeof key);
            url_decode(eq + 1, val, sizeof val);
            if(strcmp(key, "weather_entity") == 0) {
                char * wv = val; while(*wv == ' ') wv++;
                size_t wl = strlen(wv); while(wl && wv[wl - 1] == ' ') wv[--wl] = 0;
                if(wv[0]) { snprintf(went, sizeof went, "%s", wv); has_went = 1; }
            } else if(strcmp(key, "theme_mode") == 0) {
                int m = strcmp(val, "light") == 0 ? 1 : (strcmp(val, "dark") == 0 ? 2 : (strcmp(val, "auto") == 0 ? 0 : -1));
                if(m >= 0) { theme_mode = m; config_set_theme_mode(m); web_theme_mode_dirty = 1; theme_changed = 1; }
            } else {
                int idx = settings_index(key);
                if(idx >= 0) {
                    int v = setting_parse_value(&settings[idx], val);
                    if(v >= 0) {
                        if(v < settings[idx].min) v = settings[idx].min;
                        if(v > settings[idx].max) v = settings[idx].max;
                        settings[idx].val = v;
                        changed = 1;
                    }
                }
            }
        }
        q = amp ? amp + 1 : NULL;
    }
    free(copy);
    settings_normalize_lux();
    if(has_went) {
        ents_file_set("weather_entity", went);
        ent_t * we = ent_find("weather_entity");
        if(we) snprintf(we->val, sizeof we->val, "%s", went);
        ents_dirty = 1;
        ent_changed = 1;
    }
    if(changed) {
        FILE * f = fopen(SETTINGS_FILE ".tmp", "w");
        if(!f) return -1;
        settings_write_file(f);
        fclose(f);
        chmod(SETTINGS_FILE ".tmp", 0600);
        rename(SETTINGS_FILE ".tmp", SETTINGS_FILE);
        settings_dirty = 1;
    }
    return (changed || ent_changed || theme_changed) ? 1 : 0;
}

static int web_control(const char * body, size_t blen)
{
    char * copy = (char *)malloc(blen + 1);
    if(!copy) return 0;
    memcpy(copy, body, blen); copy[blen] = 0;
    char action[64] = "";
    char * q = copy;
    while(q && *q) {
        char * amp = strchr(q, '&');
        if(amp) *amp = 0;
        char * eq = strchr(q, '=');
        if(eq) {
            *eq = 0;
            if(strcmp(q, "action") == 0) url_decode(eq + 1, action, sizeof action);
        }
        q = amp ? amp + 1 : NULL;
    }
    free(copy);
    if(strcmp(action, "wake") == 0) { web_wake_req = 1; return 1; }
    if(strcmp(action, "theme_toggle") == 0) { web_theme_toggle_req = 1; return 1; }
    if(strcmp(action, "theme_auto") == 0) { theme_mode = 0; config_set_theme_mode(0); web_theme_mode_dirty = 1; return 1; }
    if(strcmp(action, "theme_light") == 0) { theme_mode = 1; config_set_theme_mode(1); web_theme_mode_dirty = 1; return 1; }
    if(strcmp(action, "theme_dark") == 0) { theme_mode = 2; config_set_theme_mode(2); web_theme_mode_dirty = 1; return 1; }
    if(strcmp(action, "relay1_on") == 0)  return relay_write(1, 1) == 0;
    if(strcmp(action, "relay1_off") == 0) return relay_write(1, 0) == 0;
    if(strcmp(action, "relay2_on") == 0)  return relay_write(2, 1) == 0;
    if(strcmp(action, "relay2_off") == 0) return relay_write(2, 0) == 0;
    return 0;
}

static int web_relay_post(const char * body, size_t blen)
{
    char * copy = (char *)malloc(blen + 1);
    if(!copy) return -1;
    memcpy(copy, body, blen); copy[blen] = 0;
    int relay = 0, on = -1;
    char * q = copy;
    while(q && *q) {
        char * amp = strchr(q, '&');
        if(amp) *amp = 0;
        char * eq = strchr(q, '=');
        if(eq) {
            *eq = 0;
            if(strcmp(q, "relay") == 0) relay = atoi(eq + 1);
            else if(strcmp(q, "on") == 0) on = atoi(eq + 1) ? 1 : 0;
        }
        q = amp ? amp + 1 : NULL;
    }
    free(copy);
    if((relay != 1 && relay != 2) || on < 0) return -1;
    return relay_write(relay, on);
}

static int web_api_settings_json(char * buf, size_t cap)
{
    int o = snprintf(buf, cap, "{");
    for(int i = 0; i < S_COUNT; i++) {
        if(settings[i].kind == 4)
            o += snprintf(buf + o, cap - (size_t)o, "%s\"%s\":%.2f", i ? "," : "", settings[i].key, settings[i].val / 100.0f);
        else
            o += snprintf(buf + o, cap - (size_t)o, "%s\"%s\":%d", i ? "," : "", settings[i].key, settings[i].val);
    }
    char we[256];
    json_escape(ENT("weather_entity"), we, sizeof we);
    o += snprintf(buf + o, cap - (size_t)o, ",\"weather_entity\":\"%s\",\"theme_mode\":\"%s\"}",
                  we, theme_mode == 1 ? "light" : (theme_mode == 2 ? "dark" : "auto"));
    return o;
}

static int web_assist_pipeline_post(const char * body, size_t blen)
{
    char * copy = (char *)malloc(blen + 1);
    if(!copy) return 0;
    memcpy(copy, body, blen); copy[blen] = 0;
    int found = 0, ok = 0;
    char val[128] = "";
    char * q = copy;
    while(q && *q) {
        char * amp = strchr(q, '&');
        if(amp) *amp = 0;
        char * eq = strchr(q, '=');
        if(eq) {
            *eq = 0;
            char key[64];
            url_decode(q, key, sizeof key);
            if(strcmp(key, "pipeline") == 0) {
                url_decode(eq + 1, val, sizeof val);
                found = 1;
            }
        }
        q = amp ? amp + 1 : NULL;
    }
    if(found) ok = assistant_set_pipeline(val);
    free(copy);
    return ok;
}

static void * web_thread(void * arg)
{
    (void)arg;
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if(srv < 0) return NULL;
    int one = 1; setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in sa; memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET; sa.sin_addr.s_addr = htonl(INADDR_ANY); sa.sin_port = htons(8080);
    if(bind(srv, (struct sockaddr *)&sa, sizeof sa) != 0 || listen(srv, 8) != 0) {
        fprintf(stderr, "web: bind/listen failed\n"); close(srv); return NULL;
    }
    fprintf(stderr, "web: listening on :8080\n");
    static char req[16384];
    static char page[114688];
    for(;;) {
        int c = accept(srv, NULL, NULL);
        if(c < 0) continue;
        struct timeval tv = {4, 0};
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        size_t len = 0;
        while(len < sizeof(req) - 1) {
            ssize_t r = recv(c, req + len, sizeof(req) - 1 - len, 0);
            if(r <= 0) break;
            len += (size_t)r; req[len] = 0;
            char * he = strstr(req, "\r\n\r\n");
            if(he) {
                size_t hlen = (size_t)(he - req) + 4, clen = 0;
                char * cl = strstr(req, "Content-Length:");
                if(!cl) cl = strstr(req, "content-length:");
                if(cl) clen = (size_t)strtoul(cl + 15, NULL, 10);
                if(len >= hlen + clen) break;
            }
        }
        if(len == 0) { close(c); continue; }
        char method[8] = {0}, path[64] = {0};
        sscanf(req, "%7s %63s", method, path);
        char * he = strstr(req, "\r\n\r\n");
        char * body = he ? he + 4 : NULL;
        size_t blen = (body && (size_t)(body - req) <= len) ? len - (size_t)(body - req) : 0;

        if(strcmp(method, "GET") == 0 && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) {
            size_t plen = web_page(page, sizeof page);
            web_respond(c, 200, "text/html; charset=utf-8", page, plen);
        } else if(strcmp(method, "POST") == 0 && strcmp(path, "/save") == 0 && body) {
            web_save(body, blen);
            ents_dirty = 1;
            web_redirect(c, "/");
        } else if(strcmp(method, "POST") == 0 && strcmp(path, "/settings") == 0 && body) {
            web_save_settings(body, blen);
            web_redirect(c, "/");
        } else if(strcmp(method, "POST") == 0 && strcmp(path, "/zb_restart") == 0) {
            system("killall socat 2>/dev/null");
            web_redirect(c, "/");
        } else if(strcmp(method, "POST") == 0 && strcmp(path, "/btproxy") == 0 && body) {
            web_btp_save(body, blen);
            web_redirect(c, "/");
        } else if(strcmp(method, "GET") == 0 && strcmp(path, "/wifi_scan") == 0) {
            wifi_scan_run();
            web_redirect(c, "/");
        } else if(strcmp(method, "POST") == 0 && strcmp(path, "/wifi") == 0 && body) {
            web_wifi_save(body, blen);
            web_redirect(c, "/");
        } else if(strcmp(method, "GET") == 0 && strcmp(path, "/state") == 0) {
            char js[512];
            int n = snprintf(js, sizeof js,
                "{\"lux\":%.2f,\"distance_mm\":%d,\"presence\":%d,\"brightness\":%d,\"sleeping\":%d,"
                "\"dark\":%d,\"theme_mode\":%d,\"ha_fail\":%d,\"wifi\":%d,\"assistant_listen\":%d,\"mic_muted\":%d,"
                "\"relay1\":%d,\"relay2\":%d}\n",
                lux_sm, dist_mm, presence_now, backlight_now, screen_sleeping,
                (int)is_dark, theme_mode, ha_fail, wifi_iface_up() ? 1 : 0,
                assistant_listen_allowed(), hw_mic_muted(), relay_read(1), relay_read(2));
            web_respond(c, 200, "application/json", js, (size_t)n);
        } else if(strcmp(method, "GET") == 0 && strcmp(path, "/api/settings") == 0) {
            char js[2048];
            int n = web_api_settings_json(js, sizeof js);
            web_respond(c, 200, "application/json", js, (size_t)n);
        } else if(strcmp(method, "POST") == 0 && strcmp(path, "/api/settings") == 0 && body) {
            int ok = web_save_settings_partial(body, blen);
            const char * js = ok >= 0 ? "{\"ok\":true}\n" : "{\"ok\":false}\n";
            web_respond(c, 200, "application/json", js, strlen(js));
        } else if(strcmp(method, "GET") == 0 && strcmp(path, "/api/assist_pipeline") == 0) {
            char pid[80], js[160];
            assistant_pipeline_get(pid, sizeof pid);
            int n = snprintf(js, sizeof js, "{\"pipeline\":\"%s\"}\n", pid);
            web_respond(c, 200, "application/json", js, (size_t)n);
        } else if(strcmp(method, "POST") == 0 && strcmp(path, "/api/assist_pipeline") == 0 && body) {
            int ok = web_assist_pipeline_post(body, blen);
            const char * js = ok ? "{\"ok\":true}\n" : "{\"ok\":false}\n";
            web_respond(c, 200, "application/json", js, strlen(js));
        } else if(strcmp(method, "POST") == 0 && strcmp(path, "/control") == 0 && body) {
            int ok = web_control(body, blen);
            const char * js = ok ? "{\"ok\":true}\n" : "{\"ok\":false}\n";
            web_respond(c, 200, "application/json", js, strlen(js));
        } else if(strcmp(method, "POST") == 0 && strcmp(path, "/relay") == 0 && body) {
            web_relay_post(body, blen);
            web_redirect(c, "/");
        } else {
            web_respond(c, 404, "text/plain; charset=utf-8", "Not found", 9);
        }
        close(c);
    }
    return NULL;
}

/* ---- tiny helpers ---- */
static lv_font_t * load_font(const char * file, int32_t size, size_t cache)
{
    char path[256];
    snprintf(path, sizeof(path), "%s%s", FONT_DIR, file);
    FILE *fp = fopen(path, "rb");
    if (!fp) { fprintf(stderr, "font open failed: %s\n", path); return NULL; }
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    void *buf = malloc((size_t)n);
    if (!buf) { fclose(fp); return NULL; }
    if (fread(buf, 1, (size_t)n, fp) != (size_t)n) { fclose(fp); free(buf); return NULL; }
    fclose(fp);
    lv_font_t *f = lv_tiny_ttf_create_data_ex(buf, (size_t)n, size, LV_FONT_KERNING_NORMAL, cache);
    if (!f) fprintf(stderr, "tiny_ttf create failed: %s\n", path);
    return f; /* buf intentionally kept: font references it for process lifetime */
}

/* optional background: raw RGB565 480x854 produced by tools/make_bg.py */
static bool bg_load(void)
{
    if(bg_loaded) return true;
    const size_t sz = (size_t)UI_W * UI_H * 2;
    FILE * fp = fopen(BG_BIN_FILE, "rb");
    if(!fp) return false;
    uint8_t * buf = malloc(sz);
    if(!buf) { fclose(fp); return false; }
    size_t n = fread(buf, 1, sz, fp);
    fclose(fp);
    if(n != sz) { free(buf); fprintf(stderr, "bg.bin: short read %zu/%zu\n", n, sz); return false; }
    memset(&bg_dsc, 0, sizeof bg_dsc);
    bg_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    bg_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    bg_dsc.header.w = UI_W;
    bg_dsc.header.h = UI_H;
    bg_dsc.header.stride = UI_W * 2;
    bg_dsc.data_size = (uint32_t)sz;
    bg_dsc.data = buf;
    bg_buf = buf;
    bg_loaded = true;
    return true;
}

static lv_obj_t * mk_label(lv_obj_t * parent, const lv_font_t * font, uint32_t color, const char * text)
{
    lv_obj_t * l = lv_label_create(parent);
    lv_label_set_text(l, text);
    if (font) lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

static void style_card(lv_obj_t * o, int32_t radius)
{
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
}

static void theme_btn_cb(lv_event_t * e);
static void update_pv_chart(void);

/* ---- theme ---- */
/* window/card surfaces (main card, page cards, overlay cards, back bars) */
static lv_obj_t * ov_cards[160];
static int ov_cards_n;

static lv_opa_t pct_to_opa(int pct)
{
    if(pct < 0) pct = 0;
    if(pct > 100) pct = 100;
    return (lv_opa_t)((pct * 255 + 50) / 100);
}
static lv_opa_t window_opa_for(bool dark)
{
    int pct = settings[dark ? S_CARD_OPA_DARK : S_CARD_OPA_LIGHT].val;
    return pct_to_opa(pct);
}
static uint32_t card_bg_for(bool dark) { return dark ? COL_CARD_BG_D : COL_CARD_BG_L; }

static void theme_cards(bool dark)
{
    uint32_t bg = card_bg_for(dark);
    lv_opa_t opa = window_opa_for(dark);
    for(int i = 0; i < ov_cards_n; i++) {
        if(!ov_cards[i]) continue;
        lv_obj_set_style_bg_color(ov_cards[i], lv_color_hex(bg), 0);
        lv_obj_set_style_bg_opa(ov_cards[i], opa, 0);
    }
}
/* overlays (opened by tapping) follow the current theme: light = light background + white cards + black text */
static void theme_walk(lv_obj_t * root, bool dark)
{
    uint32_t cnt = lv_obj_get_child_count(root);
    for(uint32_t i = 0; i < cnt; i++) {
        lv_obj_t * o = lv_obj_get_child(root, i);
        if(lv_obj_check_type(o, &lv_label_class)) {
            lv_color_t tc = lv_obj_get_style_text_color(o, 0);
            if(lv_color_eq(tc, lv_color_hex(COL_WHITE)) || lv_color_eq(tc, lv_color_hex(COL_BLACK)))
                lv_obj_set_style_text_color(o, lv_color_hex(dark ? COL_WHITE : COL_BLACK), 0);
        } else if(lv_obj_check_type(o, &lv_switch_class)) {
            lv_opa_t wopa = window_opa_for(dark);
            lv_obj_set_style_bg_color(o, lv_color_hex(dark ? 0x3A414B : 0xC7CED6), LV_PART_MAIN);
            lv_obj_set_style_bg_color(o, lv_color_hex(dark ? 0x4A5260 : 0xE0E0E0), LV_PART_INDICATOR);
            lv_obj_set_style_bg_opa(o, wopa, LV_PART_MAIN);
            lv_obj_set_style_bg_opa(o, wopa, LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(o, lv_color_hex(COL_WHITE), LV_PART_KNOB);
        } else if(lv_obj_check_type(o, &lv_obj_class)) {
            lv_color_t bg = lv_obj_get_style_bg_color(o, 0);
            if(lv_color_eq(bg, lv_color_hex(COL_PILL_BG_D)) || lv_color_eq(bg, lv_color_hex(COL_WHITE))) {
                lv_obj_set_style_bg_color(o, lv_color_hex(dark ? COL_PILL_BG_D : COL_WHITE), 0);
                lv_obj_set_style_bg_opa(o, window_opa_for(dark), 0);
            }
            lv_color_t bc = lv_obj_get_style_border_color(o, 0);
            if(lv_color_eq(bc, lv_color_hex(COL_PILL_BRD_D)) || lv_color_eq(bc, lv_color_hex(COL_GRAY_BORDER)))
                lv_obj_set_style_border_color(o, lv_color_hex(dark ? COL_PILL_BRD_D : COL_GRAY_BORDER), 0);
        } else if(lv_obj_check_type(o, &lv_arc_class)) {
            lv_obj_set_style_arc_color(o, lv_color_hex(dark ? 0x555555 : 0xD9D9D9), LV_PART_MAIN);
        }
        theme_walk(o, dark);
    }
}

static void theme_overlay(lv_obj_t * ov, bool dark)
{
    if(!ov) return;
    lv_obj_set_style_bg_color(ov, lv_color_hex(dark ? COL_BLACK : COL_GRAY_LIGHT), 0);
    lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, 0);
    if(bg_loaded) {
        int pct = settings[dark ? S_BG_OPA_DARK : S_BG_OPA_LIGHT].val;
        lv_obj_set_style_bg_image_src(ov, &bg_dsc, 0);
        lv_obj_set_style_bg_image_opa(ov, pct_to_opa(pct), 0);
    } else lv_obj_set_style_bg_image_src(ov, NULL, 0);
    theme_walk(ov, dark);
}

static void apply_theme(void)
{
    bool dark = is_dark;
    uint32_t text_primary = dark ? COL_WHITE : COL_BLACK;
    uint32_t text_sec     = dark ? COL_GRAY_BORDER : COL_GRAY_TEXT;
    uint32_t card_bg      = dark ? COL_CARD_BG_D : COL_CARD_BG_L;
    uint32_t pill_bg      = dark ? COL_PILL_BG_D : COL_WHITE;

    lv_obj_t * scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(dark ? COL_BLACK : COL_GRAY_LIGHT), 0);
    if(bg_loaded) {             /* bg.bin (RGB565 480x854); opacity per theme from settings */
        int pct = dark ? settings[S_BG_OPA_DARK].val : settings[S_BG_OPA_LIGHT].val;
        if(pct < 0) pct = 0;
        if(pct > 100) pct = 100;
        lv_obj_set_style_bg_image_src(scr, &bg_dsc, 0);
        lv_obj_set_style_bg_image_opa(scr, (lv_opa_t)((pct * 255 + 50) / 100), 0);
    }
    lv_obj_set_style_text_color(title_label, lv_color_hex(COL_WHITE), 0);   /* clock+date stay white in light theme */
    /* PV graph block stays white in both themes (incl. light) */
    lv_obj_set_style_text_color(graph_title, lv_color_hex(COL_WHITE), 0);
    lv_obj_set_style_text_color(pv_day_lbl, lv_color_hex(COL_WHITE), 0);
    lv_obj_set_style_text_color(pv_rem_lbl, lv_color_hex(COL_WHITE), 0);
    lv_obj_set_style_text_color(y_scale_max, lv_color_hex(COL_WHITE), 0);
    lv_obj_set_style_text_color(y_scale_mid, lv_color_hex(COL_WHITE), 0);
    lv_obj_set_style_text_color(y_scale_zero, lv_color_hex(COL_WHITE), 0);

    lv_obj_set_style_text_color(pct_label, lv_color_hex(text_primary), 0);
    lv_obj_set_style_text_color(home_value, lv_color_hex(text_primary), 0);
    if(lbl_home_cons) lv_obj_set_style_text_color(lbl_home_cons, lv_color_hex(text_primary), 0);
    lv_obj_set_style_text_color(pv_value, lv_color_hex(text_primary), 0);
    lv_obj_set_style_text_color(batt_val_card, lv_color_hex(text_primary), 0);
    lv_obj_set_style_text_color(batt_voltage_lbl, lv_color_hex(text_sec), 0);
    lv_obj_set_style_text_color(batt_power_lbl, lv_color_hex(text_sec), 0);

    lv_opa_t win_opa = window_opa_for(dark);
    lv_obj_set_style_bg_color(battery_card, lv_color_hex(card_bg), 0);
    lv_obj_set_style_bg_opa(battery_card, win_opa, 0);

    lv_obj_t *pills[] = {pill_home, pill_pv, pill_batt};
    for (int i = 0; i < 3; i++) {
        lv_obj_set_style_bg_color(pills[i], lv_color_hex(pill_bg), 0);
        lv_obj_set_style_bg_opa(pills[i], win_opa, 0);
    }
    lv_obj_set_style_bg_color(btn_light, lv_color_hex(pill_bg), 0);
    lv_obj_set_style_bg_opa(btn_light, win_opa, 0);
    lv_obj_set_style_bg_color(btn_home, lv_color_hex(pill_bg), 0);
    lv_obj_set_style_bg_opa(btn_home, win_opa, 0);
    lv_obj_set_style_text_color(btn_light_lbl, lv_color_hex(text_primary), 0);
    lv_obj_set_style_text_color(btn_home_lbl, lv_color_hex(text_primary), 0);
    if(light_badge) {
        lv_obj_set_style_border_color(light_badge, lv_color_hex(dark ? COL_ORANGE : COL_BLACK), 0);
        if(lbl_light_badge_lbl) lv_obj_set_style_text_color(lbl_light_badge_lbl, lv_color_hex(dark ? COL_ORANGE : COL_BLACK), 0);
    }

    lv_obj_set_style_text_color(theme_btn_lbl, lv_color_hex(text_primary), 0);
    lv_label_set_text(theme_btn_lbl, dark ? "\uE518" : "\uE51C");

    theme_overlay(battery_overlay, dark);
    theme_overlay(home_power_overlay, dark);
    theme_overlay(inverter_overlay, dark);
    theme_overlay(wifi_overlay, dark);
    theme_overlay(light_overlay, dark);
    theme_overlay(house_overlay, dark);
    theme_overlay(home_lights_overlay, dark);
    theme_overlay(curtain_overlay, dark);
    if(curtain_open_icon) lv_obj_set_style_text_color(curtain_open_icon, lv_color_hex(dark ? COL_BLUE : COL_BLACK), 0);
    if(curtain_close_icon) lv_obj_set_style_text_color(curtain_close_icon, lv_color_hex(dark ? COL_BLUE : COL_BLACK), 0);
    theme_cards(dark);
    house_apply_theme(dark);
}

static void theme_btn_cb(lv_event_t * e)
{
    (void)e;
    is_dark = !is_dark;
    apply_theme();
    update_pv_chart();
    if(theme_mode == 0) theme_write_state();
}

/* ---- pv chart (ported from yaml update_pv_chart) ---- */
/* tight "nice" ceiling for the Y axis: graph fills almost to the top */
static float pv_nice_max(float v)
{
    if(v < 0.1f) return 0.1f;
    float mag = powf(10.0f, floorf(log10f(v)));
    float f = v / mag;
    static const float steps[] = {1.0f, 1.2f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f, 10.0f};
    float m = 10.0f;
    for(size_t i = 0; i < sizeof steps / sizeof steps[0]; i++)
        if(f <= steps[i] + 1e-4f) { m = steps[i]; break; }
    return m * mag;
}

/* 0.5 / 0.45 / 1.25 / 2 / 10 — up to 2 decimals, trailing zeros trimmed */
static void fmt_scale_v(char *b, size_t n, float v)
{
    snprintf(b, n, "%.2f", v);
    char *e = b + strlen(b) - 1;
    while(e > b && *e == '0') *e-- = 0;
    if(e > b && *e == '.') *e = 0;
}

static void update_pv_chart(void)
{
    int count = pv_count;
    uint32_t grid_color = is_dark ? COL_GRAY_TEXT : COL_GRAY_BORDER;
    uint32_t line_color = COL_ORANGE;

    lv_canvas_fill_bg(pv_canvas, lv_color_hex(COL_BLACK), LV_OPA_TRANSP);

    /* dynamic Y axis: top = tight nice ceiling of the visible history max */
    float raw_max = 0.0f;
    for (int i = 0; i < count; i++) if (pv_history[i] > raw_max) raw_max = pv_history[i];
    float max_val = pv_nice_max(raw_max);

    char sb[16];
    fmt_scale_v(sb, sizeof sb, max_val);       lv_label_set_text(y_scale_max, sb);
    fmt_scale_v(sb, sizeof sb, max_val * 0.5f); lv_label_set_text(y_scale_mid, sb);
    fmt_scale_v(sb, sizeof sb, 0.0f);          lv_label_set_text(y_scale_zero, sb);

    lv_layer_t layer;
    lv_canvas_init_layer(pv_canvas, &layer);

    lv_draw_line_dsc_t grid_dsc;
    lv_draw_line_dsc_init(&grid_dsc);
    grid_dsc.color = lv_color_hex(grid_color);
    grid_dsc.width = 1;

    grid_dsc.p1.x = 0; grid_dsc.p1.y = 4; grid_dsc.p2.x = CANVAS_W; grid_dsc.p2.y = 4;
    lv_draw_line(&layer, &grid_dsc);
    grid_dsc.p1.y = CANVAS_H / 2; grid_dsc.p2.y = CANVAS_H / 2;
    lv_draw_line(&layer, &grid_dsc);
    grid_dsc.p1.y = CANVAS_H - 2; grid_dsc.p2.y = CANVAS_H - 2;
    lv_draw_line(&layer, &grid_dsc);

    if (count > 1) {
        float x_step = (float)(CANVAS_W - 1) / 55.0f;

        lv_draw_line_dsc_t fill_dsc;
        lv_draw_line_dsc_init(&fill_dsc);
        fill_dsc.color = lv_color_hex(line_color);
        fill_dsc.width = 1;
        fill_dsc.opa = LV_OPA_COVER;

        lv_draw_line_dsc_t line_dsc;
        lv_draw_line_dsc_init(&line_dsc);
        line_dsc.color = lv_color_hex(line_color);
        line_dsc.width = 3;
        line_dsc.round_start = true;
        line_dsc.round_end = true;

        for (int i = 0; i < count - 1; i++) {
            float val1 = pv_history[i];
            float val2 = pv_history[i + 1];
            float y1 = (CANVAS_H - 4.0f) - (val1 / max_val) * (CANVAS_H - 8.0f);
            float y2 = (CANVAS_H - 4.0f) - (val2 / max_val) * (CANVAS_H - 8.0f);
            int x1 = (int)(i * x_step);
            int x2 = (int)((i + 1) * x_step);

            for (int x = x1; x <= x2; x++) {
                float factor = (x2 == x1) ? 0.0f : (float)(x - x1) / (x2 - x1);
                float y_curr = y1 + factor * (y2 - y1);
                fill_dsc.p1.x = x; fill_dsc.p1.y = (int)y_curr;
                fill_dsc.p2.x = x; fill_dsc.p2.y = CANVAS_H - 2;
                lv_draw_line(&layer, &fill_dsc);
            }
            line_dsc.p1.x = x1; line_dsc.p1.y = (int)y1;
            line_dsc.p2.x = x2; line_dsc.p2.y = (int)y2;
            lv_draw_line(&layer, &line_dsc);
        }
    }
    lv_canvas_finish_layer(pv_canvas, &layer);
}

/* ---- value updates (placeholder-aware) ---- */
/* ================= time-based theme (Kyiv, EU DST) ================= */
static int last_sunday_dom(int year, int mon0)
{
    struct tm t; memset(&t, 0, sizeof t);
    t.tm_year = year - 1900; t.tm_mon = mon0; t.tm_mday = 31; t.tm_hour = 12;
    time_t tt = timegm(&t);
    struct tm r; gmtime_r(&tt, &r);
    return r.tm_mday - r.tm_wday;
}

static void kyiv_hm(int * hh, int * mm)
{
    time_t now = time(NULL);
    struct tm t; gmtime_r(&now, &t);
    int y = t.tm_year + 1900;
    struct tm a, b;
    memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
    a.tm_year = y - 1900; a.tm_mon = 2; a.tm_mday = last_sunday_dom(y, 2); a.tm_hour = 1;
    b.tm_year = y - 1900; b.tm_mon = 9; b.tm_mday = last_sunday_dom(y, 9); b.tm_hour = 1;
    time_t ta = timegm(&a), tb = timegm(&b);
    int off = 2 + ((now >= ta && now < tb) ? 1 : 0);
    int tot = ((t.tm_hour + off) % 24) * 60 + t.tm_min;
    if(hh) *hh = tot / 60;
    if(mm) *mm = tot % 60;
}

/* ---- voice assistant enable / schedule (used by web, HA and assistant.c) ---- */
int assistant_schedule_active(void)
{
    int hh = 0, mm = 0;
    kyiv_hm(&hh, &mm);
    int now = hh * 60 + mm;
    int start = settings[S_ASSIST_START].val, end = settings[S_ASSIST_END].val;
    if(start == end) return 1;               /* 24h */
    if(start < end) return now >= start && now < end;
    return now >= start || now < end;        /* window across midnight */
}

int assistant_mic_enabled(void)
{
    return settings[S_ASSIST_ON].val && settings[S_MIC_ON].val && !hw_mic_muted();
}

int assistant_listen_allowed(void)
{
    return assistant_mic_enabled() && assistant_schedule_active();
}

int assistant_volume_pct(void)
{
    return settings[S_VOLUME].val;
}

static int kyiv_hour(void)
{
    int hh;
    kyiv_hm(&hh, NULL);
    return hh;
}

/* Kyiv local weekday (0=Sun), day of month, month (1..12) and year */
static void kyiv_ymd(int * wday, int * mday, int * mon, int * year)
{
    time_t now = time(NULL);
    struct tm t; gmtime_r(&now, &t);
    int y = t.tm_year + 1900;
    struct tm a, b;
    memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
    a.tm_year = y - 1900; a.tm_mon = 2; a.tm_mday = last_sunday_dom(y, 2); a.tm_hour = 1;
    b.tm_year = y - 1900; b.tm_mon = 9; b.tm_mday = last_sunday_dom(y, 9); b.tm_hour = 1;
    time_t ta = timegm(&a), tb = timegm(&b);
    int off = 2 + ((now >= ta && now < tb) ? 1 : 0);
    time_t kt = now + off * 3600;
    struct tm k; gmtime_r(&kt, &k);
    if(wday) *wday = k.tm_wday;
    if(mday) *mday = k.tm_mday;
    if(mon) *mon = k.tm_mon + 1;
    if(year) *year = k.tm_year + 1900;
}

static void kyiv_date(int * wday, int * mday)
{
    kyiv_ymd(wday, mday, NULL, NULL);
}

static int last_auto_dark = -1;

static void theme_write_state(void)
{
    char cur = 0;
    FILE * f = fopen(THEME_STATE_FILE, "r");
    if(f) { int c = fgetc(f); if(c >= 0) cur = (char)c; fclose(f); }
    char want = is_dark ? '1' : '0';
    if(cur == want) return;                  /* don't wear out the flash for nothing */
    f = fopen(THEME_STATE_FILE, "w");
    if(f) { fputc(want, f); fclose(f); }
}

static void theme_check_time(void)
{
    if(theme_mode != 0) return;              /* fixed light/dark in config */
    int want_dark;
    if(time_known) {
        int h = kyiv_hour();
        want_dark = (h < 7 || h >= 19) ? 1 : 0;
    } else {
        want_dark = is_dark ? 1 : 0;         /* clock still 1970: keep the stored theme */
    }
    if(settings[S_LUX_THEME].val) {
        if(lux_sm >= 0) {
            float th = (float)settings[S_LUX_THRESH].val / 100.0f;
            if(lux_sm < th) last_lux_dark = 1;
            else if(lux_sm > th * 1.6f) last_lux_dark = 0;
        }
        if(last_lux_dark) want_dark = 1;
    } else {
        last_lux_dark = 0;
    }
    if(want_dark != last_auto_dark) {
        last_auto_dark = want_dark;
        if((bool)want_dark != is_dark) { is_dark = (bool)want_dark; apply_theme(); update_pv_chart(); theme_write_state(); }
    }
}

/* ================= charge/discharge arrow animation ================= */
static int charge_anim_dir = 0;   /* 1 = charging (up), -1 = discharging (down), 0 = idle */

static void anim_opa_cb(void * var, int32_t v)
{
    lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)v, 0);
}

static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y((lv_obj_t *)var, v);
}

static void charge_anim_set(int dir)
{
    if(dir == charge_anim_dir) return;
    lv_anim_delete(batt_dir_icon, anim_opa_cb);
    lv_anim_delete(batt_dir_icon, anim_y_cb);
    lv_obj_set_style_opa(batt_dir_icon, LV_OPA_COVER, 0);
    lv_obj_set_y(batt_dir_icon, 12);
    charge_anim_dir = dir;
    if(dir) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, batt_dir_icon);
        lv_anim_set_values(&a, LV_OPA_20, LV_OPA_COVER);
        lv_anim_set_duration(&a, 650);
        lv_anim_set_playback_duration(&a, 650);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_exec_cb(&a, anim_opa_cb);
        lv_anim_start(&a);

        lv_anim_init(&a);
        lv_anim_set_var(&a, batt_dir_icon);
        lv_anim_set_values(&a, 12, dir > 0 ? 8 : 16);
        lv_anim_set_duration(&a, 550);
        lv_anim_set_playback_duration(&a, 550);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_exec_cb(&a, anim_y_cb);
        lv_anim_start(&a);
    }
}

static void ui_update_values(void)
{
    if (isnan(st.battery_pct)) {
        lv_label_set_text(pct_label, "--%");
        lv_arc_set_value(batt_arc, 0);
        lv_bar_set_value(battery_bar, 0, LV_ANIM_OFF);
    } else {
        float v = st.battery_pct;
        lv_label_set_text_fmt(pct_label, "%.0f%%", v);
        lv_arc_set_value(batt_arc, (int)v);
        lv_bar_set_value(battery_bar, (int)v, LV_ANIM_OFF);
        uint32_t color = (v <= 30.0f) ? COL_RED : ((v <= 65.0f) ? COL_YELLOW : COL_GREEN);
        lv_obj_set_style_arc_color(batt_arc, lv_color_hex(color), LV_PART_INDICATOR);
        lv_obj_set_style_text_color(batt_icon_lbl, lv_color_hex(color), 0);
        lv_obj_set_style_bg_color(battery_bar, lv_color_hex(color), LV_PART_INDICATOR);
    }

    if (isnan(st.pv_power)) {
        lv_label_set_text(pv_value, "-- Вт");
        lv_arc_set_value(pv_arc, 0);
    } else {
        float v = st.pv_power;
        if (v >= 1000.0f) lv_label_set_text_fmt(pv_value, "%.1f кВт", v / 1000.0f);
        else lv_label_set_text_fmt(pv_value, "%.0f Вт", v);
        uint32_t color = (v > 10.0f) ? COL_ORANGE : COL_GRAY_TEXT;
        lv_obj_set_style_arc_color(pv_arc, lv_color_hex(color), LV_PART_INDICATOR);
        lv_obj_set_style_text_color(pv_icon_lbl, lv_color_hex(color), 0);
        int pct = (int)((v / 8000.0f) * 100.0f);
        lv_arc_set_value(pv_arc, pct > 100 ? 100 : pct);
    }

    if (isnan(st.home_power)) {
        lv_label_set_text(home_value, "-- Вт");
        lv_arc_set_value(home_arc, 0);
    } else {
        float v = st.home_power;
        if (v >= 1000.0f) lv_label_set_text_fmt(home_value, "%.1f кВт", v / 1000.0f);
        else lv_label_set_text_fmt(home_value, "%.0f Вт", v);
        float pctf = (v / 9000.0f) * 100.0f;
        uint32_t color = (pctf < 30.0f) ? COL_GREEN : ((pctf < 70.0f) ? COL_YELLOW : COL_RED);
        lv_obj_set_style_arc_color(home_arc, lv_color_hex(color), LV_PART_INDICATOR);
        lv_obj_set_style_text_color(home_icon_lbl, lv_color_hex(color), 0);
        int pct = (int)pctf;
        lv_arc_set_value(home_arc, pct > 100 ? 100 : pct);
    }
    if (isnan(st.gr2pw_power)) lv_label_set_text(lbl_home_cons, "-- Вт");
    else if (st.gr2pw_power >= 1000.0f) lv_label_set_text_fmt(lbl_home_cons, "%.1f кВт", st.gr2pw_power / 1000.0f);
    else lv_label_set_text_fmt(lbl_home_cons, "%.0f Вт", st.gr2pw_power);
    if (st.grid_off) lv_obj_remove_flag(lbl_home_grid_icon, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(lbl_home_grid_icon, LV_OBJ_FLAG_HIDDEN);

    if (isnan(st.batt_voltage)) lv_label_set_text(batt_voltage_lbl, "-- В");
    else lv_label_set_text_fmt(batt_voltage_lbl, "%.1f В", st.batt_voltage);

    if (isnan(st.battery_power)) lv_label_set_text(batt_power_lbl, "-- Вт");
    else {
        float v = st.battery_power;
        if (fabsf(v) >= 1000.0f) lv_label_set_text_fmt(batt_power_lbl, "%.2f кВт", v / 1000.0f);
        else lv_label_set_text_fmt(batt_power_lbl, "%.0f Вт", v);
    }

    if (isnan(st.pv_day)) lv_label_set_text(pv_day_lbl, "Сьогодні: -- кВт·г");
    else lv_label_set_text_fmt(pv_day_lbl, "Сьогодні: %.1f кВт·г", st.pv_day);
    if (isnan(st.pv_rem)) lv_label_set_text(pv_rem_lbl, "Залишок: -- кВт·г");
    else lv_label_set_text_fmt(pv_rem_lbl, "Залишок: %.1f кВт·г", st.pv_rem);

    if(isnan(st.bms_rem_cap)) lv_label_set_text(batt_val_card, "-- А/г");
    else lv_label_set_text_fmt(batt_val_card, "%.1f А/г", st.bms_rem_cap);
    /* inverter mode */
    if(st.inv_priority[0] && strcmp(st.inv_priority, "unknown") != 0) {
        if(strstr(st.inv_priority, "PV-Battery-Utility") || strcmp(st.inv_priority, "SBU") == 0) {
            lv_label_set_text(status_label, "SBU");
            lv_obj_set_style_text_color(status_label, lv_color_hex(COL_GREEN), 0);
        } else if(strstr(st.inv_priority, "PV-Utility-Battery") || strcmp(st.inv_priority, "SUB") == 0) {
            lv_label_set_text(status_label, "SUB");
            lv_obj_set_style_text_color(status_label, lv_color_hex(COL_BLUE), 0);
        } else {
            const char *m = st.inv_priority;
            if(strncmp(m, "PV-", 3) == 0) m += 3;
            lv_label_set_text(status_label, m);
            lv_obj_set_style_text_color(status_label, lv_color_hex(COL_GRAY_TEXT), 0);
        }
    }

    /* battery time info + direction icon */
    bool have_date = st.batt_completion_date[0] && strcmp(st.batt_completion_date, "unknown") != 0;
    if(strcmp(st.batt_status, "Заряджання") == 0) {
        if(have_date) lv_label_set_text_fmt(time_info_label, "Повний заряд через %s (%s)", st.batt_time_readable, st.batt_completion_date);
        else lv_label_set_text_fmt(time_info_label, "Повний заряд через %s", st.batt_time_readable);
        lv_label_set_text(batt_dir_icon, "\uE5D8");
        lv_obj_set_style_text_color(batt_dir_icon, lv_color_hex(COL_GREEN), 0);
        charge_anim_set(1);
    } else if(strcmp(st.batt_status, "Розряджання") == 0) {
        if(have_date) lv_label_set_text_fmt(time_info_label, "Розрядиться через %s (до %s)", st.batt_time_readable, st.batt_completion_date);
        else lv_label_set_text_fmt(time_info_label, "Розрядиться через %s", st.batt_time_readable);
        lv_label_set_text(batt_dir_icon, "\uE5DB");
        lv_obj_set_style_text_color(batt_dir_icon, lv_color_hex(COL_RED), 0);
        charge_anim_set(-1);
    } else {
        lv_label_set_text(time_info_label, "Батарея в очікуванні");
        lv_label_set_text(batt_dir_icon, "");
        charge_anim_set(0);
    }

    /* warning icon */
    bool warn = strstr(st.inv_system_status, "Running with Warnings") != NULL;
    lv_label_set_text(lbl_main_warning_icon, warn ? "\uE000" : "\uE5CA");
    lv_obj_set_style_text_color(lbl_main_warning_icon, lv_color_hex(warn ? COL_RED : COL_GREEN), 0);

}

/* ================= overlays (BMS / home power / inverter) ================= */
static void ui_update_wifi(void)
{
    wifi_info_t w;
    wifi_info_get(&w);
    lv_label_set_text(lbl_wifi_ssid, w.ssid[0] ? w.ssid : "—");
    if(w.ok) {
        lv_label_set_text(lbl_wifi_state, "Підключено");
        lv_obj_set_style_text_color(lbl_wifi_state, lv_color_hex(COL_GREEN), 0);
    } else {
        char st[72];
        if(w.state[0]) snprintf(st, sizeof st, "Немає з'єднання (%s)", w.state);
        else snprintf(st, sizeof st, "Немає з'єднання");
        lv_label_set_text(lbl_wifi_state, st);
        lv_obj_set_style_text_color(lbl_wifi_state, lv_color_hex(COL_RED), 0);
    }
    lv_label_set_text_fmt(lbl_wifi_ip, "IP: %s", w.ip[0] ? w.ip : "—");
    char gw[40];
    wifi_default_gw(gw, sizeof gw);
    lv_label_set_text_fmt(lbl_wifi_gw, "Шлюз: %s", gw[0] ? gw : "—");
    if(w.rssi) {
        int q = 2 * (w.rssi + 100);
        if(q < 0) q = 0;
        if(q > 100) q = 100;
        lv_label_set_text_fmt(lbl_wifi_sig, "Сигнал: %d dBm (%d%%)", w.rssi, q);
    } else lv_label_set_text(lbl_wifi_sig, "Сигнал: —");
    if(w.speed || w.freq) lv_label_set_text_fmt(lbl_wifi_link, "З'єднання: %d Мбіт/с, %d МГц", w.speed, w.freq);
    else lv_label_set_text(lbl_wifi_link, "З'єднання: —");
    lv_label_set_text_fmt(lbl_wifi_mac, "MAC: %s", w.mac[0] ? w.mac : "—");
}

static bool overlay_visible(lv_obj_t * ov) { return ov && !lv_obj_has_flag(ov, LV_OBJ_FLAG_HIDDEN); }

static int overlay_return_ms(void)
{
    int sec = settings[S_OVERLAY_RETURN_SEC].val;
    if(sec < 0) sec = 0;
    if(sec > 3600) sec = 3600;
    return sec * 1000;
}

static bool overlay_hold_active(void)
{
    int th = settings[S_OVERLAY_HOLD_DIST].val;
    return th > 0 && dist_mm > 0 && dist_mm <= th;
}

static void close_timer_cb(lv_timer_t * t)
{
    lv_obj_t * ov = (lv_obj_t *)lv_timer_get_user_data(t);
    if(!ov) { lv_timer_pause(t); return; }
    if(overlay_return_ms() <= 0) { lv_timer_pause(t); return; }
    if(overlay_hold_active()) { lv_timer_reset(t); return; }
    lv_obj_add_flag(ov, LV_OBJ_FLAG_HIDDEN);
    lv_timer_pause(t);
}

static void overlay_back_cb(lv_event_t * e)
{
    lv_obj_t * ov = (lv_obj_t *)lv_event_get_user_data(e);
    if(!ov) return;
    lv_obj_add_flag(ov, LV_OBJ_FLAG_HIDDEN);
    if(ov == battery_overlay && close_battery_timer) lv_timer_pause(close_battery_timer);
    else if(ov == home_power_overlay && close_home_timer) lv_timer_pause(close_home_timer);
    else if(ov == inverter_overlay && close_inverter_timer) lv_timer_pause(close_inverter_timer);
    else if(ov == wifi_overlay && close_wifi_timer) lv_timer_pause(close_wifi_timer);
    else if(ov == light_overlay && close_light_timer) lv_timer_pause(close_light_timer);
    else if(ov == house_overlay && close_house_timer) lv_timer_pause(close_house_timer);
    else if(ov == curtain_overlay) {
        if(close_curtain_timer) lv_timer_pause(close_curtain_timer);
        if(house_overlay) open_overlay(house_overlay, close_house_timer);
    }
    else if(ov == home_lights_overlay) {
        if(close_home_lights_timer) lv_timer_pause(close_home_lights_timer);
        if(house_overlay) open_overlay(house_overlay, close_house_timer);
    }
}

static void open_overlay(lv_obj_t * ov, lv_timer_t * t)
{
    lv_obj_remove_flag(ov, LV_OBJ_FLAG_HIDDEN);
    if(t) {
        int ms = overlay_return_ms();
        if(ms <= 0) lv_timer_pause(t);
        else { lv_timer_set_period(t, (uint32_t)ms); lv_timer_reset(t); lv_timer_resume(t); }
    }
}

static void overlay_timers_refresh(void)
{
    int ms = overlay_return_ms();
    lv_timer_t * ts[] = { close_battery_timer, close_home_timer, close_inverter_timer,
                          close_wifi_timer, close_light_timer, close_house_timer, close_home_lights_timer,
                          close_curtain_timer };
    lv_obj_t * ovs[] = { battery_overlay, home_power_overlay, inverter_overlay,
                         wifi_overlay, light_overlay, house_overlay, home_lights_overlay,
                         curtain_overlay };
    for(size_t i = 0; i < sizeof(ts) / sizeof(ts[0]); i++) {
        if(!ts[i]) continue;
        if(ms > 0) lv_timer_set_period(ts[i], (uint32_t)ms);
        if(ovs[i] && overlay_visible(ovs[i])) {
            if(ms <= 0) lv_timer_pause(ts[i]);
            else lv_timer_resume(ts[i]);
        }
    }
}

static void battery_card_cb(lv_event_t * e) { (void)e; ha_refresh_bms(); ui_update_bms(); open_overlay(battery_overlay, close_battery_timer); }
static void pill_home_cb(lv_event_t * e) { (void)e; ha_refresh_home(); ui_update_home(); house_refresh_history(); ui_update_house_energy(); open_overlay(home_power_overlay, close_home_timer); }
static void pill_pv_cb(lv_event_t * e) { (void)e; ha_refresh_inv(); ui_update_inverter(); open_overlay(inverter_overlay, close_inverter_timer); }
static void pill_batt_cb(lv_event_t * e) { (void)e; ha_refresh_bms(); ui_update_bms(); open_overlay(battery_overlay, close_battery_timer); }
static void wifi_icon_cb(lv_event_t * e) { (void)e; ui_update_wifi(); open_overlay(wifi_overlay, close_wifi_timer); }

/* ---- light.corridor control (brightness + colour temperature) ---- */
/* ---- Сторінка «Світло»: 21 світило + 2 датчики ---- */
static bool lp_service(const char * svc, const char * entity, const char * extra)
{
    if(!ha_enabled) return false;
    char path[96], body[320];
    snprintf(path, sizeof path, "/api/services/light/%s", svc);
    if(extra && extra[0]) snprintf(body, sizeof body, "{\"entity_id\":\"%s\",%s}", entity, extra);
    else snprintf(body, sizeof body, "{\"entity_id\":\"%s\"}", entity);
    return http_post(path, body, NULL, 0);
}

static void ha_refresh_light(void)
{
    if(!ha_enabled) return;
    uint32_t now = lv_tick_get();
    for(int i = 0; i < LP_N_LIGHTS; i++) {
        char path[128], body[2048], v[64];
        snprintf(path, sizeof path, "/api/states/%s", lp_entity[i]);
        if(!http_get(path, body, sizeof body)) continue;
        int actual_on = 0;
        if(json_get(body, "state", v, sizeof v)) actual_on = (strcmp(v, "on") == 0);
        int bri = 0;
        if(json_get(body, "brightness", v, sizeof v)) bri = atoi(v);
        int actual_pct = 0;
        if(actual_on) {
            if(bri > 0) actual_pct = light_pct_from_state(1, bri);
            else actual_pct = 100;
        }

        bool hold = false;
        if(lp_pend_on[i] >= 0) {
            if((int32_t)(lp_pend_until[i] - now) <= 0) lp_pend_on[i] = -1;
            else if(actual_on == lp_pend_on[i]) lp_pend_on[i] = -1;
            else hold = true;
        }
        if(lp_pend_pct[i] >= 0) {
            if((int32_t)(lp_pend_until[i] - now) <= 0) lp_pend_pct[i] = -1;
            else if(actual_pct == lp_pend_pct[i]) lp_pend_pct[i] = -1;
            else hold = true;
        }
        if(!hold) { lp_on[i] = actual_on; lp_pct[i] = actual_pct; }
    }
    {
        char body[2048], v[64];
        if(http_get("/api/states/sensor.kitchen_temp", body, sizeof body) && json_get(body, "state", v, sizeof v)
           && strcmp(v, "unavailable") != 0 && strcmp(v, "unknown") != 0) {
            float x = (float)strtod(v, NULL); lp_temp = isnan(x) ? NAN : x;
        } else lp_temp = NAN;
        if(http_get("/api/states/sensor.ble_humidity_3f59c8629421", body, sizeof body) && json_get(body, "state", v, sizeof v)
           && strcmp(v, "unavailable") != 0 && strcmp(v, "unknown") != 0) {
            float x = (float)strtod(v, NULL); lp_hum = isnan(x) ? NAN : x;
        } else lp_hum = NAN;
    }
}

static void ui_update_light(void)
{
    if(!light_overlay) return;
    for(int i = 0; i < LP_N_LIGHTS; i++) {
        if(!lp_card[i]) continue;
        if(lp_name_lbl[i]) {
            const char * nm = lp_title(i);
            if(strcmp(lv_label_get_text(lp_name_lbl[i]), nm) != 0) lv_label_set_text(lp_name_lbl[i], nm);
        }
        int on = (lp_on[i] == 1);
        int unknown = (lp_on[i] < 0);
        if(lp_icon[i]) lv_obj_set_style_text_color(lp_icon[i], lv_color_hex(on ? COL_ORANGE : COL_GRAY_TEXT), 0);
        if(lp_status[i]) lv_label_set_text(lp_status[i], unknown ? "…" : (on ? "Увімкнено" : "Вимкнено"));
        if(lp_sw[i]) {
            if(on) lv_obj_add_state(lp_sw[i], LV_STATE_CHECKED);
            else lv_obj_remove_state(lp_sw[i], LV_STATE_CHECKED);
        }
        if(lp_dim[i]) {
            int pct = on ? lp_pct[i] : 0;
            if(pct < 0) pct = 0;
            if(pct > 100) pct = 100;
            if(lp_pct_lbl[i]) lv_label_set_text_fmt(lp_pct_lbl[i], "%d%%", pct);
            if(lp_slider[i] && !lv_obj_has_state(lp_slider[i], LV_STATE_PRESSED))
                lv_slider_set_value(lp_slider[i], pct, LV_ANIM_OFF);
        }
    }
    if(lp_sensor_temp_lbl) {
        if(isnan(lp_temp)) lv_label_set_text(lp_sensor_temp_lbl, "—");
        else lv_label_set_text_fmt(lp_sensor_temp_lbl, "%.1f\u00B0C", (double)lp_temp);
    }
    if(lp_sensor_hum_lbl) {
        if(isnan(lp_hum)) lv_label_set_text(lp_sensor_hum_lbl, "—");
        else lv_label_set_text_fmt(lp_sensor_hum_lbl, "%.0f%%", (double)lp_hum);
    }
    if(lbl_light_badge_lbl) {
        int on_cnt = 0;
        for(int i = 0; i < LP_N_LIGHTS; i++) if(lp_on[i] == 1) on_cnt++;
        char b[8]; snprintf(b, sizeof b, "%d", on_cnt);
        if(strcmp(lv_label_get_text(lbl_light_badge_lbl), b) != 0) lv_label_set_text(lbl_light_badge_lbl, b);
    }
}

static void ha_refresh_curtain(void)
{
    if(!ha_enabled) return;
    char body[2048], s[32], v[64];
    if(!http_get("/api/states/" CURTAIN_ENTITY, body, sizeof body)) return;
    s[0] = 0;
    if(!json_get(body, "state", s, sizeof s) || !s[0]) snprintf(s, sizeof s, "—");
    snprintf(curtain_state, sizeof curtain_state, "%s", s);
    int p = -1;
    if(json_get(body, "current_position", v, sizeof v) && strcmp(v, "null") != 0)
        p = atoi(v);
    if(p < 0 && strcmp(s, "open") == 0) p = 100;
    else if(p < 0 && strcmp(s, "closed") == 0) p = 0;
    if(p < 0) p = curtain_pos;
    if(p < 0) p = 0;
    if(p > 100) p = 100;
    curtain_pos = p;
}

/* a drag used to scroll the light list must not toggle a light on release */
static void lp_scroll_event_cb(lv_event_t * e)
{
    if(lv_event_get_code(e) == LV_EVENT_SCROLL_BEGIN) lp_drag_guard = true;
}

static void lp_indev_event_cb(lv_event_t * e)
{
    lv_event_code_t c = lv_event_get_code(e);
    lv_indev_t * indev = lv_indev_active();
    if(!indev) return;
    if(c == LV_EVENT_PRESSED) {
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        lp_press_y = p.y;
        lp_drag_guard = false;
    } else if(c == LV_EVENT_PRESSING) {
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        int dy = (int)p.y - (int)lp_press_y;
        if(dy < 0) dy = -dy;
        if(dy > 8) lp_drag_guard = true;
    }
}

static void lp_toggle(int idx)
{
    if(idx < 0 || idx >= LP_N_LIGHTS) return;
    if(lp_drag_guard) return;
    if(lp_on[idx] < 0) return;
    uint32_t now = lv_tick_get();
    if(now - lp_last_toggle_ms < 200) return;
    lp_last_toggle_ms = now;
    int want = lp_on[idx] ? 0 : 1;
    lp_on[idx] = want;
    if(lp_dim[idx]) {
        if(want && lp_pct[idx] <= 0) lp_pct[idx] = 100;
        lp_pend_pct[idx] = want ? lp_pct[idx] : 0;
    } else lp_pend_pct[idx] = -1;
    lp_pend_on[idx] = want;
    lp_pend_until[idx] = now + 8000u;
    ui_update_light();
    bool ok;
    if(want && lp_dim[idx]) {
        char ex[48]; snprintf(ex, sizeof ex, "\"brightness_pct\":%d", lp_pct[idx]);
        ok = lp_service("turn_on", lp_entity[idx], ex);
    } else ok = lp_service(want ? "turn_on" : "turn_off", lp_entity[idx], NULL);
    if(!ok) {
        lp_pend_on[idx] = -1;
        lp_pend_pct[idx] = -1;
        ha_refresh_light();
        ui_update_light();
    }
}

static void light_item_cb(lv_event_t * e)
{
    lp_toggle((int)(intptr_t)lv_event_get_user_data(e));
}

static void light_sw_cb(lv_event_t * e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if(lp_drag_guard) {
        /* LVGL has already flipped the switch visually; put it back after a drag */
        if(idx >= 0 && idx < LP_N_LIGHTS && lp_sw[idx]) {
            if(lp_on[idx] == 1) lv_obj_add_state(lp_sw[idx], LV_STATE_CHECKED);
            else lv_obj_remove_state(lp_sw[idx], LV_STATE_CHECKED);
        }
        return;
    }
    lp_toggle(idx);
}

static void light_bright_cb(lv_event_t * e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if(idx < 0 || idx >= LP_N_LIGHTS || !lp_dim[idx] || !lp_slider[idx]) return;
    lv_event_code_t c = lv_event_get_code(e);
    int pct = (int)lv_slider_get_value(lp_slider[idx]);
    if(pct < 0) pct = 0;
    if(pct > 100) pct = 100;
    if(c == LV_EVENT_VALUE_CHANGED) {
        if(lp_pct_lbl[idx]) lv_label_set_text_fmt(lp_pct_lbl[idx], "%d%%", pct);
        return;
    }
    if(c != LV_EVENT_RELEASED) return;
    lp_on[idx] = pct > 0 ? 1 : 0;
    lp_pct[idx] = pct;
    lp_pend_on[idx] = lp_on[idx];
    lp_pend_pct[idx] = pct;
    lp_pend_until[idx] = lv_tick_get() + 8000u;
    ui_update_light();
    bool ok;
    if(pct <= 0) ok = lp_service("turn_off", lp_entity[idx], NULL);
    else {
        char ex[48]; snprintf(ex, sizeof ex, "\"brightness_pct\":%d", pct);
        ok = lp_service("turn_on", lp_entity[idx], ex);
    }
    if(!ok) {
        lp_pend_on[idx] = -1;
        lp_pend_pct[idx] = -1;
        ha_refresh_light();
        ui_update_light();
    }
}

static void btn_light_cb(lv_event_t * e) { (void)e; if(lp_scroll) lv_obj_scroll_to_y(lp_scroll, 0, LV_ANIM_OFF); ha_refresh_light(); ui_update_light(); open_overlay(light_overlay, close_light_timer); }
static void btn_home_cb(lv_event_t * e)
{
    (void)e;
    open_overlay(house_overlay, close_house_timer);
    house_refresh_states();
    ha_refresh_curtain();
    ui_update_house();
    house_refresh_weather();
    ui_update_house_weather();
    house_refresh_history();
    ui_update_house_energy();
    ui_update_house_lights();
}

/* transparent container: no background, border or shadow (theme not re-applied) */
static lv_obj_t * ov_plain(lv_obj_t * parent, int x, int y, int w, int h)
{
    lv_obj_t * c = lv_obj_create(parent);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_size(c, w, h);
    lv_obj_set_style_radius(c, 0, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_shadow_width(c, 0, 0);
    lv_obj_set_style_pad_all(c, 0, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

static lv_obj_t * ov_card(lv_obj_t * parent, int x, int y, int w, int h)
{
    lv_obj_t * c = lv_obj_create(parent);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_size(c, w, h);
    lv_obj_set_style_radius(c, 20, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(card_bg_for(is_dark)), 0);
    lv_obj_set_style_bg_opa(c, window_opa_for(is_dark), 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(COL_PILL_BRD_D), 0);
    lv_obj_set_style_pad_all(c, 0, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    if(ov_cards_n < (int)(sizeof ov_cards / sizeof ov_cards[0])) ov_cards[ov_cards_n++] = c;
    return c;
}

/* full-width semi-transparent theme back bar shared by every page overlay */
static lv_obj_t * overlay_back_bar(lv_obj_t * ov, const char * title, lv_obj_t ** lbl_out)
{
    lv_obj_t * bar = ov_card(ov, 0, 0, UI_W, 52);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_shadow_width(bar, 0, 0);
    lv_obj_add_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bar, overlay_back_cb, LV_EVENT_CLICKED, ov);
    lv_obj_t * ic = mk_label(bar, f_icons_small, COL_WHITE, "\uE5CB");
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, 16, 0);
    if(lbl_out) *lbl_out = ic;
    lv_obj_t * lb = mk_label(bar, f_label, COL_WHITE, title);
    lv_obj_align(lb, LV_ALIGN_LEFT_MID, 48, 0);
    return bar;
}

static lv_obj_t * mk_arc(lv_obj_t * parent, int x, int y, int size, uint32_t color)
{
    lv_obj_t * arc = lv_arc_create(parent);
    lv_obj_set_pos(arc, x, y);
    lv_obj_set_size(arc, size, size);
    lv_arc_set_bg_angles(arc, 135, 45);
    lv_arc_set_angles(arc, 135, 45);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    return arc;
}

static lv_obj_t * overlay_base(lv_obj_t * scr)
{
    lv_obj_t * ov = lv_obj_create(scr);
    lv_obj_set_pos(ov, 0, 0);
    lv_obj_set_size(ov, 480, 854);
    lv_obj_set_style_bg_color(ov, lv_color_hex(is_dark ? COL_BLACK : COL_GRAY_LIGHT), 0);
    lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, 0);
    if(bg_loaded) {
        lv_obj_set_style_bg_image_src(ov, &bg_dsc, 0);
        lv_obj_set_style_bg_image_opa(ov, pct_to_opa(settings[is_dark ? S_BG_OPA_DARK : S_BG_OPA_LIGHT].val), 0);
    }
    lv_obj_set_style_border_width(ov, 0, 0);
    lv_obj_set_style_pad_all(ov, 0, 0);
    lv_obj_remove_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ov, LV_OBJ_FLAG_HIDDEN);
    return ov;
}

static lv_obj_t * make_overlay(lv_obj_t * scr, const char * title, lv_obj_t ** back_lbl_out, lv_obj_t ** title_lbl_out)
{
    lv_obj_t * ov = overlay_base(scr);
    lv_obj_t * back = overlay_back_bar(ov, title, back_lbl_out);
    lv_obj_t * title_lbl = lv_obj_get_child(back, 1);
    if(title_lbl_out) *title_lbl_out = title_lbl;
    return ov;
}

/* ---------- BMS values ---------- */
static void ui_update_bms(void)
{
    if(isnan(st.bms_rem_cap)) lv_label_set_text(lbl_bms_rem, "--");
    else lv_label_set_text_fmt(lbl_bms_rem, "%.1f", st.bms_rem_cap);

    if(!isnan(st.bms_rem_cap) && !isnan(st.bms_full_cap) && st.bms_full_cap > 0) {
        lv_arc_set_range(arc_bms_rem, 0, (int32_t)st.bms_full_cap);
        lv_arc_set_value(arc_bms_rem, (int32_t)st.bms_rem_cap);
        float pct = st.bms_rem_cap / st.bms_full_cap * 100.0f;
        uint32_t c = (pct <= 33.0f) ? COL_RED : ((pct <= 66.0f) ? COL_YELLOW : COL_GREEN);
        lv_obj_set_style_arc_color(arc_bms_rem, lv_color_hex(c), LV_PART_INDICATOR);
    }

    if(isnan(st.batt_voltage)) lv_label_set_text(lbl_bms_volts, "Напруга: -- В");
    else lv_label_set_text_fmt(lbl_bms_volts, "Напруга: %.1f В", st.batt_voltage);

    if(isnan(st.bms_cycles)) lv_label_set_text(lbl_bms_cycles, "Цикли: --");
    else lv_label_set_text_fmt(lbl_bms_cycles, "Цикли: %.0f", st.bms_cycles);

    if(isnan(st.bms_max_cell)) lv_label_set_text(lbl_bms_max_cell, "Макс: -- В");
    else lv_label_set_text_fmt(lbl_bms_max_cell, "Макс: %.3f В", st.bms_max_cell);

    if(isnan(st.bms_min_cell)) lv_label_set_text(lbl_bms_min_cell, "Мін: -- В");
    else lv_label_set_text_fmt(lbl_bms_min_cell, "Мін: %.3f В", st.bms_min_cell);

    if(isnan(st.bms_avg_cell)) lv_label_set_text(lbl_bms_avg_cell, "Серед.: -- В");
    else lv_label_set_text_fmt(lbl_bms_avg_cell, "Серед.: %.3f В", st.bms_avg_cell);

    if(isnan(st.bms_delta)) lv_label_set_text(lbl_bms_delta, "Дельта: -- В");
    else lv_label_set_text_fmt(lbl_bms_delta, "Дельта: %.3f В", st.bms_delta);

    if(st.bms_protections[0]) lv_label_set_text_fmt(lbl_bms_prot, "BMS: %s", st.bms_protections);
    else lv_label_set_text(lbl_bms_prot, "BMS: --");

    if(st.bms_balancers[0] && strcmp(st.bms_balancers, "unknown") != 0 && strcmp(st.bms_balancers, "None") != 0)
        lv_label_set_text_fmt(lbl_bms_bal, "Балансування: %s", st.bms_balancers);
    else lv_label_set_text(lbl_bms_bal, "Балансування: -");
}

/* ---------- home power values ---------- */
static void ui_update_home(void)
{
    if(isnan(st.gr2pw_power)) {
        lv_obj_add_flag(arc_gr2pw, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_gr2pw_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_gr2pw_val, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(lbl_gr2pw_unavail, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(arc_gr2pw, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(lbl_gr2pw_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(lbl_gr2pw_val, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_gr2pw_unavail, LV_OBJ_FLAG_HIDDEN);
        float v = st.gr2pw_power;
        int pct = (int)(v / 9000.0f * 100.0f);
        lv_arc_set_value(arc_gr2pw, pct > 100 ? 100 : (pct < 0 ? 0 : pct));
        uint32_t color = (v < 2000.0f) ? COL_GREEN : ((v < 5000.0f) ? COL_YELLOW : COL_RED);
        lv_obj_set_style_arc_color(arc_gr2pw, lv_color_hex(color), LV_PART_INDICATOR);
        lv_obj_set_style_text_color(lbl_gr2pw_icon, lv_color_hex(color), 0);
        lv_obj_set_style_text_color(lbl_gr2pw_val, lv_color_hex(color), 0);
        if(v >= 1000.0f) lv_label_set_text_fmt(lbl_gr2pw_val, "%.1f кВт", v / 1000.0f);
        else lv_label_set_text_fmt(lbl_gr2pw_val, "%.0f Вт", v);
    }

    if(isnan(st.inv220_power)) {
        lv_obj_add_flag(arc_inv220, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_inv220_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_inv220_val, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(lbl_inv220_unavail, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(arc_inv220, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(lbl_inv220_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(lbl_inv220_val, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_inv220_unavail, LV_OBJ_FLAG_HIDDEN);
        float v = st.inv220_power;
        int pct = (int)(v / 9000.0f * 100.0f);
        lv_arc_set_value(arc_inv220, pct > 100 ? 100 : (pct < 0 ? 0 : pct));
        uint32_t color = (v < 2000.0f) ? COL_GREEN : ((v < 5000.0f) ? COL_YELLOW : COL_RED);
        lv_obj_set_style_arc_color(arc_inv220, lv_color_hex(color), LV_PART_INDICATOR);
        lv_obj_set_style_text_color(lbl_inv220_icon, lv_color_hex(color), 0);
        lv_obj_set_style_text_color(lbl_inv220_val, lv_color_hex(color), 0);
        if(v >= 1000.0f) lv_label_set_text_fmt(lbl_inv220_val, "%.1f кВт", v / 1000.0f);
        else lv_label_set_text_fmt(lbl_inv220_val, "%.0f Вт", v);
    }

    if(isnan(st.gr2pw_volt)) lv_label_set_text(lbl_gr2pw_volt, "-- В");
    else {
        lv_label_set_text_fmt(lbl_gr2pw_volt, "%.0f В", st.gr2pw_volt);
        int pct = (int)(st.gr2pw_volt / 300.0f * 100.0f);
        lv_arc_set_value(arc_gr2pw_volt, pct > 100 ? 100 : pct);
    }
    if(isnan(st.din_volt)) lv_label_set_text(lbl_1din_volt, "-- В");
    else {
        lv_label_set_text_fmt(lbl_1din_volt, "%.0f В", st.din_volt);
        int pct = (int)(st.din_volt / 300.0f * 100.0f);
        lv_arc_set_value(arc_1din_volt, pct > 100 ? 100 : pct);
    }

    if(isnan(st.daily_energy)) lv_label_set_text(lbl_daily_en_val, "-- кВ.год");
    else lv_label_set_text_fmt(lbl_daily_en_val, "%.1f кВ.год", st.daily_energy);
    if(isnan(st.monthly_energy)) lv_label_set_text(lbl_monthly_en_val, "-- кВ.год");
    else lv_label_set_text_fmt(lbl_monthly_en_val, "%.1f кВ.год", st.monthly_energy);

    if(isnan(st.forecast_today)) lv_label_set_text(lbl_forecast_today_val, "--.--");
    else lv_label_set_text_fmt(lbl_forecast_today_val, "%.2f", st.forecast_today);
    if(isnan(st.forecast_tomorrow)) lv_label_set_text(lbl_forecast_tomorrow_val, "--.--");
    else lv_label_set_text_fmt(lbl_forecast_tomorrow_val, "%.2f", st.forecast_tomorrow);
    if(isnan(st.forecast_total)) lv_label_set_text(lbl_forecast_row2_val, "--");
    else lv_label_set_text_fmt(lbl_forecast_row2_val, "%.1f кВ·год", st.forecast_total);
}

/* ---------- inverter values ---------- */
static void ui_update_inverter(void)
{
    if(st.inv_site_mode[0] && strcmp(st.inv_site_mode, "unknown") != 0) lv_label_set_text(lbl_inv_site_mode, st.inv_site_mode);
    else lv_label_set_text(lbl_inv_site_mode, "--");

    if(st.inv_power_flow[0] && strcmp(st.inv_power_flow, "unknown") != 0) lv_label_set_text(lbl_inv_power_flow, st.inv_power_flow);
    else lv_label_set_text(lbl_inv_power_flow, "--");

    bool warn = strstr(st.inv_system_status, "Running with Warnings") != NULL;
    lv_label_set_text(lbl_inv_warning_icon, warn ? "\uE000" : "\uE5CA");
    lv_obj_set_style_text_color(lbl_inv_warning_icon, lv_color_hex(warn ? COL_RED : COL_GREEN), 0);

    if(st.inv_alarm_context[0] && strcmp(st.inv_alarm_context, "unknown") != 0) lv_label_set_text(lbl_inv_alarm_context, st.inv_alarm_context);
    else lv_label_set_text(lbl_inv_alarm_context, "Немає проблем");
    if(st.inv_warning_details[0] && strcmp(st.inv_warning_details, "unknown") != 0) lv_label_set_text(lbl_inv_warning_details, st.inv_warning_details);
    else lv_label_set_text(lbl_inv_warning_details, "Все працює стабільно");

    if(isnan(st.inv_pv1_power)) lv_label_set_text(lbl_inv_pv1_power, "-- Вт");
    else if(fabsf(st.inv_pv1_power) >= 1000.0f) lv_label_set_text_fmt(lbl_inv_pv1_power, "%.2f кВт", st.inv_pv1_power / 1000.0f);
    else lv_label_set_text_fmt(lbl_inv_pv1_power, "%.0f Вт", st.inv_pv1_power);

    if(isnan(st.inv_pv2_power)) lv_label_set_text(lbl_inv_pv2_power, "-- Вт");
    else if(fabsf(st.inv_pv2_power) >= 1000.0f) lv_label_set_text_fmt(lbl_inv_pv2_power, "%.2f кВт", st.inv_pv2_power / 1000.0f);
    else lv_label_set_text_fmt(lbl_inv_pv2_power, "%.0f Вт", st.inv_pv2_power);

    if(isnan(st.inv_pv1_voltage)) lv_label_set_text(lbl_inv_pv1_voltage, "-- В");
    else lv_label_set_text_fmt(lbl_inv_pv1_voltage, "%.1f В", st.inv_pv1_voltage);
    if(isnan(st.inv_pv2_voltage)) lv_label_set_text(lbl_inv_pv2_voltage, "-- В");
    else lv_label_set_text_fmt(lbl_inv_pv2_voltage, "%.1f В", st.inv_pv2_voltage);

    if(isnan(st.inv_pv_gen_day)) lv_label_set_text(lbl_inv_pv_gen_day, "-- кВт·год");
    else lv_label_set_text_fmt(lbl_inv_pv_gen_day, "%.2f кВт·год", st.inv_pv_gen_day);
    if(isnan(st.inv_pv1_gen_day)) lv_label_set_text(lbl_inv_pv1_gen_day, "-- кВт");
    else lv_label_set_text_fmt(lbl_inv_pv1_gen_day, "%.1f кВт", st.inv_pv1_gen_day);
    if(isnan(st.inv_pv2_gen_day)) lv_label_set_text(lbl_inv_pv2_gen_day, "-- кВт");
    else lv_label_set_text_fmt(lbl_inv_pv2_gen_day, "%.1f кВт", st.inv_pv2_gen_day);

    if(lbl_inv_out_icon) {
        const char * icon = "\U000F0D3E";
        if(strcmp(st.inv_output_priority, "PV-Battery-Utility") == 0) icon = "\U000F1901";
        lv_label_set_text(lbl_inv_out_icon, icon);
    }
    if(lbl_inv_out_val) {
        if(st.inv_output_priority[0] && strcmp(st.inv_output_priority, "unknown") != 0)
            lv_label_set_text(lbl_inv_out_val, st.inv_output_priority);
        else lv_label_set_text(lbl_inv_out_val, "--");
    }
    if(lbl_inv_chg_icon) lv_label_set_text(lbl_inv_chg_icon, "\U000F05F1");
    if(lbl_inv_chg_val) {
        if(st.inv_charge_priority[0] && strcmp(st.inv_charge_priority, "unknown") != 0)
            lv_label_set_text(lbl_inv_chg_val, st.inv_charge_priority);
        else lv_label_set_text(lbl_inv_chg_val, "--");
    }
    if(lbl_inv_temp_inv) {
        if(isnan(st.inv_temp_inverter)) lv_label_set_text(lbl_inv_temp_inv, "-- °C");
        else lv_label_set_text_fmt(lbl_inv_temp_inv, "%.1f °C", st.inv_temp_inverter);
    }
    if(lbl_inv_temp_pv) {
        if(isnan(st.inv_temp_pv)) lv_label_set_text(lbl_inv_temp_pv, "-- °C");
        else lv_label_set_text_fmt(lbl_inv_temp_pv, "%.1f °C", st.inv_temp_pv);
    }
    if(lbl_inv_temp_dcdc) {
        if(isnan(st.inv_temp_dcdc)) lv_label_set_text(lbl_inv_temp_dcdc, "-- °C");
        else lv_label_set_text_fmt(lbl_inv_temp_dcdc, "%.1f °C", st.inv_temp_dcdc);
    }
}

/* ---------- HA overlay fetchers ---------- */
static void ha_refresh_bms(void)
{
    if(!ha_enabled) return;
    char s[300];
    if(ha_fetch_key("bms_full_cap", s, sizeof s)) st.bms_full_cap = val_or_nan(s);
    if(ha_fetch_key("bms_cycles", s, sizeof s)) st.bms_cycles = val_or_nan(s);
    if(ha_fetch_key("bms_avg_cell", s, sizeof s)) st.bms_avg_cell = val_or_nan(s);
    if(ha_fetch_key("bms_delta", s, sizeof s)) st.bms_delta = val_or_nan(s);
    if(ha_fetch_key("bms_max_cell", s, sizeof s)) st.bms_max_cell = val_or_nan(s);
    if(ha_fetch_key("bms_min_cell", s, sizeof s)) st.bms_min_cell = val_or_nan(s);
    if(ha_fetch_key("bms_protections", s, sizeof s)) {
        if(strcmp(s, "unknown") == 0) s[0] = 0;
        strncpy(st.bms_protections, s, sizeof st.bms_protections - 1);
    }
    if(ha_fetch_key("bms_balancers", s, sizeof s)) strncpy(st.bms_balancers, s, sizeof st.bms_balancers - 1);
}

static void ha_refresh_home(void)
{
    if(!ha_enabled) return;
    char s[300];
    if(ha_fetch_key("gr2pw_power", s, sizeof s)) st.gr2pw_power = val_or_nan(s);
    if(ha_fetch_key("inv220_power", s, sizeof s)) st.inv220_power = val_or_nan(s);
    if(ha_fetch_key("gr2pw_volt", s, sizeof s)) st.gr2pw_volt = val_or_nan(s);
    if(ha_fetch_key("din_volt", s, sizeof s)) st.din_volt = val_or_nan(s);
    if(ha_fetch_key("daily_energy", s, sizeof s)) st.daily_energy = val_or_nan(s);
    if(ha_fetch_key("monthly_energy", s, sizeof s)) st.monthly_energy = val_or_nan(s);
    if(ha_fetch_key("forecast_today", s, sizeof s)) st.forecast_today = val_or_nan(s);
    if(ha_fetch_key("forecast_tomorrow", s, sizeof s)) st.forecast_tomorrow = val_or_nan(s);
    if(ha_fetch_key("forecast_total", s, sizeof s)) st.forecast_total = val_or_nan(s);
}

static void ha_refresh_inv(void)
{
    if(!ha_enabled) return;
    char s[300];
    if(ha_fetch_key("inv_site_mode", s, sizeof s)) strncpy(st.inv_site_mode, s, sizeof st.inv_site_mode - 1);
    if(ha_fetch_key("inv_power_flow", s, sizeof s)) strncpy(st.inv_power_flow, s, sizeof st.inv_power_flow - 1);
    if(ha_fetch_key("inv_output_priority", s, sizeof s)) strncpy(st.inv_output_priority, s, sizeof st.inv_output_priority - 1);
    if(ha_fetch_key("inv_charge_priority", s, sizeof s)) strncpy(st.inv_charge_priority, s, sizeof st.inv_charge_priority - 1);
    if(ha_fetch_key("inv_alarm_context", s, sizeof s)) strncpy(st.inv_alarm_context, s, sizeof st.inv_alarm_context - 1);
    if(ha_fetch_key("inv_warning_details", s, sizeof s)) strncpy(st.inv_warning_details, s, sizeof st.inv_warning_details - 1);
    if(ha_fetch_key("inv_pv1_power", s, sizeof s)) st.inv_pv1_power = val_or_nan(s);
    if(ha_fetch_key("inv_pv2_power", s, sizeof s)) st.inv_pv2_power = val_or_nan(s);
    if(ha_fetch_key("inv_pv1_voltage", s, sizeof s)) st.inv_pv1_voltage = val_or_nan(s);
    if(ha_fetch_key("inv_pv2_voltage", s, sizeof s)) st.inv_pv2_voltage = val_or_nan(s);
    if(ha_fetch_key("inv_pv_gen_day", s, sizeof s)) st.inv_pv_gen_day = val_or_nan(s);
    if(ha_fetch_key("inv_pv1_gen_day", s, sizeof s)) st.inv_pv1_gen_day = val_or_nan(s);
    if(ha_fetch_key("inv_pv2_gen_day", s, sizeof s)) st.inv_pv2_gen_day = val_or_nan(s);
    if(ha_fetch_key("inv_temp_inverter", s, sizeof s)) st.inv_temp_inverter = val_or_nan(s);
    if(ha_fetch_key("inv_temp_pv", s, sizeof s)) st.inv_temp_pv = val_or_nan(s);
    if(ha_fetch_key("inv_temp_dcdc", s, sizeof s)) st.inv_temp_dcdc = val_or_nan(s);
}

/* ---------- build overlays ---------- */

/* ================= Home page ("Дім") UI + callbacks ================= */
static void house_close_timers_on_open_lights(void)
{
    if(close_house_timer) lv_timer_pause(close_house_timer);
}

static lv_obj_t * home_switch_create(lv_obj_t * parent, int x, int y, lv_event_cb_t cb, void * ud)
{
    lv_obj_t * sw = lv_switch_create(parent);
    lv_obj_set_pos(sw, x, y);
    lv_obj_set_size(sw, 50, 28);
    lv_obj_set_style_border_width(sw, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x3A414B), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x4A5260), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sw, lv_color_hex(COL_BLUE), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, lv_color_hex(COL_WHITE), LV_PART_KNOB);
    lv_obj_set_ext_click_area(sw, 8);
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, ud);
    return sw;
}

static int house_light_configured_count(int * on_count)
{
    int m = 0, on = 0;
    for(int i = 0; i < HOUSE_N_LIGHTS; i++) {
        char key[40]; snprintf(key, sizeof key, "home_light_%d_entity", i + 1);
        const char * e = ENT(key);
        if(!e || !e[0]) continue;
        m++;
        if(h_lights_on[i] == 1) on++;
    }
    if(on_count) *on_count = on;
    return m;
}

static bool house_service_entity(const char * domain, const char * svc, const char * entity, const char * extra)
{
    if(!ha_enabled) return false;
    char path[128], body[320];
    snprintf(path, sizeof path, "/api/services/%s/%s", domain, svc);
    if(extra && extra[0]) snprintf(body, sizeof body, "{\"entity_id\":\"%s\",%s}", entity, extra);
    else snprintf(body, sizeof body, "{\"entity_id\":\"%s\"}", entity);
    return http_post(path, body, NULL, 0);
}

static bool house_lights_service_all(int on)
{
    if(!ha_enabled) return false;
    char body[1200]; int o = 0;
    o += snprintf(body + o, sizeof body - (size_t)o, "{\"entity_id\":[");
    int n = 0;
    for(int i = 0; i < HOUSE_N_LIGHTS; i++) {
        char key[40]; snprintf(key, sizeof key, "home_light_%d_entity", i + 1);
        const char * e = ENT(key);
        if(!e || !e[0]) continue;
        o += snprintf(body + o, sizeof body - (size_t)o, "%s\"%s\"", n ? "," : "", e);
        n++;
        if(o >= (int)sizeof body - 40) break;
    }
    snprintf(body + o, sizeof body - (size_t)o, "]}");
    if(!n) return false;
    char path[96]; snprintf(path, sizeof path, "/api/services/light/%s", on ? "turn_on" : "turn_off");
    return http_post(path, body, NULL, 0);
}

static void house_light_item_cb(lv_event_t * e);
static void house_light_sw_cb(lv_event_t * e);
static void house_lights_all_sw_cb(lv_event_t * e);
static void house_curtain_card_cb(lv_event_t * e);
static void house_tv_sw_cb(lv_event_t * e);
static void house_tv_card_cb(lv_event_t * e);
static void house_clim_step_cb(lv_event_t * e);
static void house_clim_mode_cb(lv_event_t * e);
static void house_boiler_step_cb(lv_event_t * e);
static void house_boiler_mode_cb(lv_event_t * e);

static const char * house_weekday_short(const char * dt)
{
    static char out[8];
    int y = 0, mo = 0, d = 0;
    if(!dt || sscanf(dt, "%d-%d-%d", &y, &mo, &d) != 3) return "--";
    struct tm tm; memset(&tm, 0, sizeof tm);
    tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d; tm.tm_hour = 12;
    time_t t = timegm(&tm);
    struct tm g; gmtime_r(&t, &g);
    static const char * D[7] = {"Нд", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"};
    snprintf(out, sizeof out, "%s:", D[(g.tm_wday % 7 + 7) % 7]);
    return out;
}

static void ui_update_house_clock(void)
{
    static char last_t[16] = "", last_d[64] = "";
    char tbuf[16] = "--:--", dbuf[64] = "";
    if(time_known) {
        int hh, mm, wd, md, mon, yr;
        kyiv_hm(&hh, &mm);
        kyiv_ymd(&wd, &md, &mon, &yr);
        static const char * WD_FULL[7] = {"Неділя", "Понеділок", "Вівторок", "Середа", "Четвер", "П'ятниця", "Субота"};
        static const char * MON_GEN[12] = {"січня", "лютого", "березня", "квітня", "травня", "червня",
                                           "липня", "серпня", "вересня", "жовтня", "листопада", "грудня"};
        int wi = (wd % 7 + 7) % 7;
        int mi = mon >= 1 && mon <= 12 ? mon - 1 : 0;
        snprintf(tbuf, sizeof tbuf, "%02d:%02d", hh, mm);
        snprintf(dbuf, sizeof dbuf, "%s, %d %s", WD_FULL[wi], md, MON_GEN[mi]);
    }
    if(h_time_lbl && strcmp(tbuf, last_t) != 0) { strcpy(last_t, tbuf); lv_label_set_text(h_time_lbl, tbuf); }
    if(h_date_lbl && strcmp(dbuf, last_d) != 0) { strcpy(last_d, dbuf); lv_label_set_text(h_date_lbl, dbuf); }
}

static void ui_update_house_weather(void)
{
    if(!h_weather_icon) return;
    if(!h_w_valid || !h_w_cond[0]) {
        lv_label_set_text(h_weather_icon, "\uE2BD");
        lv_label_set_text(h_weather_temp, "--");
        lv_label_set_text(h_weather_cond, "Немає даних");
    } else {
        lv_label_set_text(h_weather_icon, weather_icon_for(h_w_cond));
        if(isnan(h_w_temp)) lv_label_set_text(h_weather_temp, "--");
        else lv_label_set_text_fmt(h_weather_temp, "%+.1f%s", h_w_temp, h_w_unit[0] ? h_w_unit : "\u00B0C");
        char cb[128];
        if(!isnan(h_w_low)) snprintf(cb, sizeof cb, "%s, %.0f%s", weather_uk_for(h_w_cond), h_w_low, h_w_unit[0] ? h_w_unit : "\u00B0C");
        else snprintf(cb, sizeof cb, "%s", weather_uk_for(h_w_cond));
        lv_label_set_text(h_weather_cond, cb);
    }
    for(int i = 0; i < 3; i++) {
        if(!h_fc_day[i]) continue;
        if(i < h_fc_n) {
            lv_label_set_text(h_fc_day[i], house_weekday_short(h_fc[i].date));
            lv_label_set_text(h_fc_icon[i], weather_icon_for(h_fc[i].cond));
            if(isnan(h_fc[i].temp)) lv_label_set_text(h_fc_temp[i], "--");
            else lv_label_set_text_fmt(h_fc_temp[i], "%+.0f\u00B0", h_fc[i].temp);
        } else {
            lv_label_set_text(h_fc_day[i], "--");
            lv_label_set_text(h_fc_icon[i], "");
            lv_label_set_text(h_fc_temp[i], "--");
        }
    }
}

static void ui_update_house_energy(void)
{
    const int ptop = 78, pbot = 206, px = 48, pw = 384;
    const int ph = pbot - ptop;
    if(!h_en_hist_valid) {
        lv_label_set_text(h_en_max_lbl, "--");
        lv_label_set_text(h_en_mid_lbl, "--");
        lv_label_set_text(h_en_zero_lbl, "0");
        for(int i = 0; i < 24; i++) if(h_en_bar[i]) lv_obj_add_flag(h_en_bar[i], LV_OBJ_FLAG_HIDDEN);
        return;
    }
    float mx = 0.0f;
    for(int i = 0; i < 24; i++) if(h_en_hourly[i] > mx) mx = h_en_hourly[i];
    if(mx < 0.1f) mx = 0.1f;
    float scale = ceilf(mx * 10.0f) / 10.0f;
    if(scale <= 0.0f) scale = 0.1f;
    lv_label_set_text_fmt(h_en_max_lbl, "%.1f", scale);
    lv_label_set_text_fmt(h_en_mid_lbl, "%.1f", scale * 0.5f);
    lv_label_set_text(h_en_zero_lbl, "0");
    for(int i = 0; i < 24; i++) {
        if(!h_en_bar[i]) continue;
        float v = h_en_hourly[i];
        int h = (int)lroundf(v / scale * (float)ph);
        if(h < 0) h = 0;
        if(h > ph) h = ph;
        if(v > 0.0001f && h < 2) h = 2;
        int x = px + (int)((float)i * ((float)pw / 24.0f)) + 4;
        lv_obj_set_pos(h_en_bar[i], x, pbot - h);
        lv_obj_set_size(h_en_bar[i], 9, h);
        if(v > 0.0001f) lv_obj_remove_flag(h_en_bar[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(h_en_bar[i], LV_OBJ_FLAG_HIDDEN);
    }
}

static void ui_update_house_lights(void)
{
    if(!home_lights_overlay) return;
    h_ui_busy = true;
    for(int i = 0; i < HOUSE_N_LIGHTS; i++) {
        char key[40], nkey[40];
        snprintf(key, sizeof key, "home_light_%d_entity", i + 1);
        snprintf(nkey, sizeof nkey, "home_light_%d_name", i + 1);
        const char * e = ENT(key);
        lv_obj_t * card = h_lights_card[i];
        if(!card) continue;
        if(!e || !e[0]) {
            lv_obj_add_flag(card, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(card, LV_OBJ_FLAG_HIDDEN);
        const char * nm = ENT(nkey);
        lv_label_set_text(h_lights_name[i], (nm && nm[0]) ? nm : e);
        int on = (h_lights_on[i] == 1);
        lv_label_set_text(h_lights_status[i], on ? "Увімкнено" : "Вимкнено");
        lv_obj_set_style_text_color(h_lights_icon[i], lv_color_hex(on ? COL_ORANGE : COL_GRAY_TEXT), 0);
        if(on) lv_obj_add_state(h_lights_sw[i], LV_STATE_CHECKED);
        else lv_obj_remove_state(h_lights_sw[i], LV_STATE_CHECKED);
    }
    h_ui_busy = false;
}

static const char * curtain_state_text(void)
{
    if(strcmp(curtain_state, "open") == 0) return "Відкрито";
    if(strcmp(curtain_state, "closed") == 0) return "Зачинено";
    if(strcmp(curtain_state, "opening") == 0) return "Відкривається";
    if(strcmp(curtain_state, "closing") == 0) return "Закривається";
    if(!curtain_state[0] || strcmp(curtain_state, "—") == 0 ||
       strcmp(curtain_state, "unavailable") == 0 || strcmp(curtain_state, "unknown") == 0)
        return "Немає даних";
    return curtain_state;
}

/* lower-case wording for the one-line curtain status */
static const char * curtain_status_word(void)
{
    if(strcmp(curtain_state, "open") == 0) return "відчинені";
    if(strcmp(curtain_state, "closed") == 0) return "зачинені";
    if(strcmp(curtain_state, "opening") == 0) return "відчиняються";
    if(strcmp(curtain_state, "closing") == 0) return "зачиняються";
    if(!curtain_state[0] || strcmp(curtain_state, "—") == 0 ||
       strcmp(curtain_state, "unavailable") == 0 || strcmp(curtain_state, "unknown") == 0)
        return "немає даних";
    return curtain_state;
}

static void curtain_canvas_draw(lv_obj_t * canvas, int maxw, int ph, int pw, bool left, int pos)
{
    if(!canvas || maxw <= 0 || ph <= 0) return;
    if(pw < 1) pw = 1;
    if(pw > maxw) pw = maxw;

    lv_canvas_fill_bg(canvas, lv_color_black(), LV_OPA_TRANSP);
    int midy = ph / 2;
    float half_h = (ph > 1) ? (float)(ph - 1) / 2.0f : 1.0f;
    for(int y = 0; y < ph; y++) {
        float t = 1.0f - fabsf((float)y - half_h) / (half_h + 0.0001f);
        int pinch = pos >= 80 ? (int)(pw * 0.12f * t) : 0;
        if(pinch > pw / 2 - 1) pinch = pw / 2 - 1;
        if(pinch < 0) pinch = 0;
        int x0 = left ? pinch : maxw - pw + pinch;
        int x1 = left ? pw - pinch : maxw - pinch;
        if(x0 < 0) x0 = 0;
        if(x1 > maxw) x1 = maxw;
        for(int x = x0; x < x1; x++) {
            int local = left ? x : (maxw - 1 - x);
            if(local < 0) local = 0;
            if(local >= pw) local = pw - 1;
            int fold = local % 8;
            bool dark = local < pw / 2;
            lv_color_t col;
            if(pos >= 80 && abs(y - midy) <= 4) {
                col = lv_color_hex(0x475569);
            } else if(y < 6 && (local % 10) < 2) {
                col = lv_color_hex(0x2F3B47);
            } else if(y >= ph - 4 && ((local / 5) % 2 == 0)) {
                col = dark ? lv_color_hex(0x4A5A6B) : lv_color_hex(0xB6C3D1);
            } else if(dark) {
                if(fold < 2) col = lv_color_hex(0x3E4C59);
                else if(fold == 5 || fold == 6) col = lv_color_hex(0x788896);
                else col = lv_color_hex(0x5B6B7C);
            } else {
                if(fold < 2) col = lv_color_hex(0x94A3B8);
                else if(fold == 5 || fold == 6) col = lv_color_hex(0xE2E8F0);
                else col = lv_color_hex(0xCBD5E1);
            }
            lv_canvas_set_px(canvas, x, y, col, LV_OPA_COVER);
        }
    }
    lv_obj_invalidate(canvas);
}

static void curtain_apply_panels(lv_obj_t * left, lv_obj_t * right,
                                 lv_obj_t * tie_l, lv_obj_t * tie_r,
                                 int span_w, int panel_h, int left_x, int top, int pos)
{
    if(!left || !right) return;
    if(pos < 0) pos = 0;
    if(pos > 100) pos = 100;
    int maxw = span_w / 2;
    if(maxw < 6) maxw = 6;
    int minw = span_w >= 120 ? span_w * 12 / 100 : (span_w >= 60 ? 8 : 6);
    if(minw < 6) minw = 6;
    if(minw > maxw) minw = maxw;
    int pw;
    if(pos <= 25) {
        pw = maxw - (maxw / 4) * pos / 25;                 /* 0% max -> 25% = 75% of half */
    } else if(pos <= 50) {
        pw = maxw * 3 / 4 - (maxw / 4) * (pos - 25) / 25;  /* 25% -> 50% = half */
    } else {
        pw = maxw / 2 - ((maxw / 2 - minw) * (pos - 50)) / 50; /* 50% -> open = minw */
    }
    if(pw < minw) pw = minw;
    if(pw > maxw) pw = maxw;

    /* canvases keep their full width so the hourglass shape can be redrawn cheaply */
    lv_obj_set_pos(left, left_x, top);
    lv_obj_set_size(left, maxw, panel_h);
    lv_obj_set_pos(right, left_x + span_w - maxw, top);
    lv_obj_set_size(right, maxw, panel_h);
    curtain_canvas_draw(left, maxw, panel_h, pw, true, pos);
    curtain_canvas_draw(right, maxw, panel_h, pw, false, pos);

    if(tie_l) lv_obj_add_flag(tie_l, LV_OBJ_FLAG_HIDDEN);
    if(tie_r) lv_obj_add_flag(tie_r, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t * curtain_blob(lv_obj_t * parent, int x, int y, int w, int h, uint32_t color, int radius)
{
    if(w < 2) w = 2;
    if(h < 2) h = 2;
    lv_obj_t * o = lv_obj_create(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_shadow_width(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static bool curtain_is_day(void)
{
    if(curtain_force_night) return false;
    time_t now = time(NULL);
    struct tm lt;
    localtime_r(&now, &lt);
    return lt.tm_hour >= 6 && lt.tm_hour < 18;
}

static void curtain_show(lv_obj_t * o, bool show)
{
    if(!o) return;
    if(show) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void curtain_scene_apply(curtain_scene_t * s, bool day)
{
    if(!s || !s->glass) return;
    lv_obj_set_style_bg_color(s->glass, lv_color_hex(day ? 0x87CEEB : 0x07152B), 0);
    lv_obj_set_style_bg_grad_color(s->glass, lv_color_hex(day ? 0xD8F3FF : 0x1B2D52), 0);
    curtain_show(s->sun, day);
    for(int i = 0; i < 4; i++) curtain_show(s->sun_ray[i], day);
    for(int i = 0; i < 6; i++) curtain_show(s->cloud[i], day);
    curtain_show(s->moon, !day);
    for(int i = 0; i < 8; i++) curtain_show(s->star[i], !day);
}

static void curtain_make_cloud(lv_obj_t * parent, int x, int y, int cw, int ch, lv_obj_t * out[3])
{
    out[0] = curtain_blob(parent, x, y, cw, ch, 0xFFFFFF, ch / 2);
    out[1] = curtain_blob(parent, x + cw / 6, y - ch / 2, cw * 3 / 5, ch * 3 / 2, 0xFFFFFF, ch / 2);
    out[2] = curtain_blob(parent, x + cw * 2 / 3, y - ch / 4, cw / 3, ch, 0xFFFFFF, ch / 2);
    for(int i = 0; i < 3; i++) {
        if(!out[i]) continue;
        lv_obj_set_style_bg_grad_color(out[i], lv_color_hex(0xDCEEF9), 0);
        lv_obj_set_style_bg_grad_dir(out[i], LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_shadow_width(out[i], 4, 0);
        lv_obj_set_style_shadow_color(out[i], lv_color_hex(0x3C648C), 0);
        lv_obj_set_style_shadow_opa(out[i], 35, 0);
        lv_obj_set_style_shadow_offset_y(out[i], 1, 0);
    }
}

static void curtain_glass_draw_cb(lv_event_t * e)
{
    lv_obj_t * glass = lv_event_get_user_data(e);
    lv_layer_t * layer = lv_event_get_layer(e);
    if(!glass || !layer) return;
    lv_area_t a;
    lv_obj_get_coords(glass, &a);
    int w = a.x2 - a.x1 + 1;
    int h = a.y2 - a.y1 + 1;
    assist_draw_line(layer, a.x1 + w * 13 / 100, a.y1 + h * 8 / 100,
                     a.x1 + w * 42 / 100, a.y1 + h * 96 / 100,
                     10, lv_color_hex(0xFFFFFF), 46);
    assist_draw_line(layer, a.x1 + w * 46 / 100, a.y1 + h * 3 / 100,
                     a.x1 + w * 76 / 100, a.y1 + h * 92 / 100,
                     7, lv_color_hex(0xFFFFFF), 58);
}

static lv_obj_t * curtain_make_window(lv_obj_t * parent, int x, int y, int w, int h, curtain_scene_t * scene)
{
    if(!scene) return NULL;
    memset(scene, 0, sizeof *scene);

    /* the window itself is narrower than the curtains: panels overhang its edges */
    int inset = w >= 200 ? 24 : 6;
    int frame_x = x + inset;
    int frame_w = w - inset * 2;
    int frame_y = y + 8;
    int frame_h = h - 8;
    int iw = frame_w - 12;
    int ih = frame_h - 24;
    int top = 12;
    int panel_left = x + 4;
    int span_w = w - 8;
    int panel_top = y + 12;
    int panel_h = h - 4;
    scene->span_w = span_w;
    scene->panel_h = panel_h;
    scene->panel_left = panel_left;
    scene->panel_top = panel_top;

    /* white two-pane window, metal rod and ball finials from the reference */
    lv_obj_t * frame = lv_obj_create(parent);
    lv_obj_set_pos(frame, frame_x, frame_y);
    lv_obj_set_size(frame, frame_w, frame_h);
    lv_obj_set_style_radius(frame, 7, 0);
    lv_obj_set_style_bg_color(frame, lv_color_hex(0xF7F9FB), 0);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(frame, lv_color_hex(0xC2CCD6), 0);
    lv_obj_set_style_border_width(frame, 2, 0);
    lv_obj_set_style_shadow_width(frame, 14, 0);
    lv_obj_set_style_shadow_color(frame, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_opa(frame, 42, 0);
    lv_obj_set_style_shadow_offset_y(frame, 4, 0);
    lv_obj_set_style_pad_all(frame, 0, 0);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * rod = curtain_blob(parent, x - 6, y - 2, w + 12, 7, 0xCBD5E1, 3);
    lv_obj_set_style_bg_grad_color(rod, lv_color_hex(0x475569), 0);
    lv_obj_set_style_bg_grad_dir(rod, LV_GRAD_DIR_VER, 0);
    lv_obj_t * ball_l = curtain_blob(parent, x - 12, y - 5, 11, 11, 0xDCE5ED, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_grad_color(ball_l, lv_color_hex(0x5D6C7C), 0);
    lv_obj_set_style_bg_grad_dir(ball_l, LV_GRAD_DIR_VER, 0);
    lv_obj_t * ball_r = curtain_blob(parent, x + w + 2, y - 5, 11, 11, 0xDCE5ED, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_grad_color(ball_r, lv_color_hex(0x5D6C7C), 0);
    lv_obj_set_style_bg_grad_dir(ball_r, LV_GRAD_DIR_VER, 0);
    lv_obj_t * sill = curtain_blob(parent, frame_x - 4, y + h - 4, frame_w + 8, 8, 0xE8EEF4, 3);
    lv_obj_set_style_bg_grad_color(sill, lv_color_hex(0xB9C5D1), 0);
    lv_obj_set_style_bg_grad_dir(sill, LV_GRAD_DIR_VER, 0);

    lv_obj_t * glass = lv_obj_create(frame);
    lv_obj_set_pos(glass, 6, top);
    lv_obj_set_size(glass, iw, ih);
    lv_obj_set_style_radius(glass, 3, 0);
    lv_obj_set_style_bg_color(glass, lv_color_hex(0x87CEEB), 0);
    lv_obj_set_style_bg_grad_color(glass, lv_color_hex(0xD8F3FF), 0);
    lv_obj_set_style_bg_grad_dir(glass, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(glass, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(glass, 0, 0);
    lv_obj_set_style_pad_all(glass, 0, 0);
    lv_obj_remove_flag(glass, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(glass, LV_OBJ_FLAG_CLICKABLE);
    scene->glass = glass;
    lv_obj_add_event_cb(glass, curtain_glass_draw_cb, LV_EVENT_DRAW_MAIN_END, glass);

    /* day: sun with four rays + two clouds; night: moon with craters + stars */
    int sun_sz = iw >= 150 ? 30 : (iw >= 70 ? 16 : 6);
    if(sun_sz < 4) sun_sz = 4;
    int sx = iw * 16 / 100;
    int sy = ih * 14 / 100;
    if(sx < sun_sz / 2 + 5) sx = sun_sz / 2 + 5;
    if(sy < sun_sz / 2 + 4) sy = sun_sz / 2 + 4;
    scene->sun = curtain_blob(glass, sx, sy, sun_sz, sun_sz, 0xFFF3B0, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_grad_color(scene->sun, lv_color_hex(0xEAB308), 0);
    lv_obj_set_style_bg_grad_dir(scene->sun, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_shadow_width(scene->sun, sun_sz / 2 + 8, 0);
    lv_obj_set_style_shadow_color(scene->sun, lv_color_hex(0xFFD166), 0);
    lv_obj_set_style_shadow_opa(scene->sun, 70, 0);
    lv_obj_set_style_shadow_offset_y(scene->sun, 0, 0);

    int cw = iw * 24 / 100;
    int ch = ih * 8 / 100;
    if(cw < 10) cw = 10;
    if(ch < 3) ch = 3;
    curtain_make_cloud(glass, iw * 54 / 100, ih * 22 / 100, cw, ch, &scene->cloud[0]);
    cw = iw * 17 / 100;
    ch = ih * 6 / 100;
    if(cw < 8) cw = 8;
    if(ch < 2) ch = 2;
    curtain_make_cloud(glass, iw * 30 / 100, ih * 58 / 100, cw, ch, &scene->cloud[3]);

    int moon_sz = iw >= 150 ? 28 : 7;
    if(moon_sz < 5) moon_sz = 5;
    int mx = iw - moon_sz - 10;
    if(mx < 4) mx = 4;
    scene->moon = curtain_blob(glass, mx, 8, moon_sz, moon_sz, 0xF4E6A8, LV_RADIUS_CIRCLE);
    scene->moon_spot[0] = curtain_blob(scene->moon, moon_sz / 3, moon_sz / 4,
                                       moon_sz / 5 > 1 ? moon_sz / 5 : 2,
                                       moon_sz / 5 > 1 ? moon_sz / 5 : 2,
                                       0xD7C57D, LV_RADIUS_CIRCLE);
    scene->moon_spot[1] = curtain_blob(scene->moon, moon_sz / 2, moon_sz / 2,
                                       moon_sz / 6 > 1 ? moon_sz / 6 : 2,
                                       moon_sz / 6 > 1 ? moon_sz / 6 : 2,
                                       0xD7C57D, LV_RADIUS_CIRCLE);

    for(int i = 0; i < 8; i++) {
        int ss = (i % 3 == 0 && iw >= 150) ? 3 : 2;
        int stx = iw * (8 + (i * 29) % 82) / 100;
        int sty = ih * (7 + (i * 41) % 72) / 100;
        if(stx + ss > iw) stx = iw - ss;
        if(sty + ss > ih) sty = ih - ss;
        scene->star[i] = curtain_blob(glass, stx, sty, ss, ss, 0xE8F0FF, LV_RADIUS_CIRCLE);
    }

    /* two vertical glass panes; the left leaf is one third of the window */
    int mull_x = 6 + iw / 3 - 2;
    curtain_blob(frame, mull_x, top, 4, ih, 0xE2E7EC, 1);

    /* fabric panels are canvases: exact two-tone shape, pleats and tied hourglass */
    int maxw = span_w / 2;
    if(maxw < 6) maxw = 6;
    for(int s = 0; s < 2; s++) {
        lv_obj_t * panel = lv_canvas_create(parent);
        if(s == 0) scene->left = panel; else scene->right = panel;
        lv_draw_buf_t * db = lv_draw_buf_create(maxw, panel_h, LV_COLOR_FORMAT_ARGB8888, 0);
        if(db) lv_canvas_set_draw_buf(panel, db);
        lv_obj_set_style_bg_opa(panel, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(panel, 0, 0);
        lv_obj_set_style_shadow_width(panel, 0, 0);
        lv_obj_set_style_radius(panel, 0, 0);
        lv_obj_set_style_pad_all(panel, 0, 0);
        lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(panel, LV_OBJ_FLAG_CLICKABLE);
        scene->tie[s] = NULL;
    }

    curtain_apply_panels(scene->left, scene->right, scene->tie[0], scene->tie[1],
                         scene->span_w, scene->panel_h, scene->panel_left, scene->panel_top,
                         curtain_pos < 0 ? 0 : curtain_pos);
    curtain_scene_apply(scene, curtain_is_day());
    return frame;
}
static void curtain_make_icon(lv_obj_t * parent, int x, int y, int size)
{
    if(size < 20) size = 20;
    lv_obj_t * frame = lv_obj_create(parent);
    lv_obj_set_pos(frame, x, y);
    lv_obj_set_size(frame, size, size);
    lv_obj_set_style_radius(frame, 6, 0);
    lv_obj_set_style_bg_color(frame, lv_color_hex(0xF7F9FB), 0);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(frame, lv_color_hex(0xC2CCD6), 0);
    lv_obj_set_style_border_width(frame, 2, 0);
    lv_obj_set_style_shadow_width(frame, 0, 0);
    lv_obj_set_style_pad_all(frame, 0, 0);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_CLICKABLE);

    curtain_blob(frame, 4, 4, size - 8, size - 8, 0xBFE3F7, 2);
    curtain_blob(frame, 4 + (size - 8) / 3 - 1, 4, 2, size - 8, 0xE2E8F0, 1);
    int cw = size * 20 / 100;
    if(cw < 6) cw = 6;
    curtain_blob(frame, 3, 4, cw, size - 8, 0x5B6B7C, 2);
    curtain_blob(frame, size - 3 - cw, 4, cw, size - 8, 0x5B6B7C, 2);
}

static void ui_update_curtain(void)
{
    int pos = curtain_preview_pos >= 0 ? curtain_preview_pos : (curtain_pos < 0 ? 0 : curtain_pos);
    const char * st = curtain_preview_pos >= 0 ? (pos > 0 ? "відчинені" : "зачинені") : curtain_status_word();
    if(h_curtain_status) {
        lv_label_set_text_fmt(h_curtain_status, "%s · %d%%", curtain_state_text(), pos);
        lv_obj_set_style_text_color(h_curtain_status,
            lv_color_hex(strcmp(curtain_state, "open") == 0 ? COL_BLUE : COL_GRAY_TEXT), 0);
    }
    if(curtain_title_lbl) {
        lv_label_set_text_fmt(curtain_title_lbl, "Штори у вітальні · %s · %d%%", st, pos);
        lv_obj_set_style_text_color(curtain_title_lbl, lv_color_hex(COL_WHITE), 0);
    }
    if(curtain_open_icon) lv_obj_set_style_text_color(curtain_open_icon, lv_color_hex(is_dark ? COL_BLUE : COL_BLACK), 0);
    if(curtain_close_icon) lv_obj_set_style_text_color(curtain_close_icon, lv_color_hex(is_dark ? COL_BLUE : COL_BLACK), 0);
    bool day = curtain_is_day();
    curtain_scene_apply(&curtain_scene, day);
    curtain_apply_panels(curtain_scene.left, curtain_scene.right,
                         curtain_scene.tie[0], curtain_scene.tie[1],
                         curtain_scene.span_w, curtain_scene.panel_h,
                         curtain_scene.panel_left, curtain_scene.panel_top, pos);
}

static void house_mode_button_style(int i, bool active)
{
    if(!h_clim_mode_btn[i]) return;
    static const uint32_t active_col[3] = {0xE07A1F, 0x2F81F7, 0x5A6270};
    uint32_t bg = active ? active_col[i] : (is_dark ? COL_PILL_BG_D : COL_WHITE);
    lv_obj_set_style_bg_color(h_clim_mode_btn[i], lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(h_clim_mode_btn[i], active ? 220 : window_opa_for(is_dark), 0);
    if(h_clim_mode_lbl[i])
        lv_obj_set_style_text_color(h_clim_mode_lbl[i], lv_color_hex(active ? COL_WHITE : (is_dark ? COL_WHITE : COL_BLACK)), 0);
}

static void house_boiler_mode_button_style(int i, bool active)
{
    if(i < 0 || i >= 4 || !h_boiler_mode_btn[i]) return;
    static const uint32_t active_col[4] = {0x22C55E, 0x5A6270, 0xE5484D, 0xE07A1F};
    uint32_t bg = active ? active_col[i] : (is_dark ? COL_PILL_BG_D : COL_WHITE);
    lv_obj_set_style_bg_color(h_boiler_mode_btn[i], lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(h_boiler_mode_btn[i], active ? 220 : window_opa_for(is_dark), 0);
    if(h_boiler_mode_lbl[i])
        lv_obj_set_style_text_color(h_boiler_mode_lbl[i], lv_color_hex(active ? COL_WHITE : (is_dark ? COL_WHITE : COL_BLACK)), 0);
}

static void ui_update_boiler(void)
{
    if(!h_card_boiler) return;
    if(h_boiler_icon)
        lv_obj_set_style_text_color(h_boiler_icon,
            lv_color_hex(h_boiler_heating == 1 ? 0xE5484D : COL_GRAY_TEXT), 0);
    if(h_boiler_mode >= 0 && h_boiler_mode < 4)
        lv_label_set_text(h_boiler_state_lbl, h_boiler_mode_name[h_boiler_mode]);
    else lv_label_set_text(h_boiler_state_lbl, "—");
    if(h_boiler_state_lbl) {
        uint32_t sc = h_boiler_mode == 2 ? 0xE5484D : (h_boiler_mode == 3 ? 0xE07A1F : COL_GRAY_TEXT);
        lv_obj_set_style_text_color(h_boiler_state_lbl, lv_color_hex(sc), 0);
    }
    if(h_boiler_target == h_boiler_target) lv_label_set_text_fmt(h_boiler_target_lbl, "%.0f°C", (double)h_boiler_target);
    else lv_label_set_text(h_boiler_target_lbl, "--°C");

    for(int i = 0; i < 4; i++) house_boiler_mode_button_style(i, h_boiler_mode == i);

    int pct = 0;
    if(h_boiler_target == h_boiler_target) {
        float t = h_boiler_target;
        if(t < 50.0f) t = 50.0f;
        if(t > 70.0f) t = 70.0f;
        pct = (int)((t - 50.0f) / 20.0f * 100.0f + 0.5f);
        lv_obj_remove_flag(h_boiler_scale_marker, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(h_boiler_scale_marker, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_width(h_boiler_scale_fill, 416 * pct / 100);
    lv_obj_set_pos(h_boiler_scale_marker, 16 + 416 * pct / 100 - 6, 134);

    uint32_t wc = COL_GRAY_TEXT;
    float warm_l = h_boiler_warm[0] ? val_or_nan(h_boiler_warm) : NAN;
    if(!isnan(warm_l)) {
        if(warm_l <= 0.0f) wc = 0x1D4ED8;
        else if(warm_l <= 100.0f) wc = 0xE07A1F;
        else wc = 0xE5484D;
    }
    if(h_boiler_warm_lbl) lv_obj_set_style_text_color(h_boiler_warm_lbl, lv_color_hex(wc), 0);
    if(h_boiler_warm_val) lv_obj_set_style_text_color(h_boiler_warm_val, lv_color_hex(wc), 0);
    if(h_boiler_warm[0]) lv_label_set_text_fmt(h_boiler_warm_val, "%s L", h_boiler_warm);
    else lv_label_set_text(h_boiler_warm_val, "-- L");
    bool time_is_countdown = h_boiler_time[0] && strpbrk(h_boiler_time, "0123456789") != NULL;
    if(time_is_countdown) lv_label_set_text(h_boiler_time_val, h_boiler_time);
    else lv_label_set_text(h_boiler_time_val, "--");
}

static void ui_update_house(void)
{
    if(!house_overlay) return;
    h_ui_busy = true;

    /* connection + wifi */
    wifi_info_t w; memset(&w, 0, sizeof w); wifi_info_get(&w);
    if(h_conn_ok == 1) {
        lv_label_set_text(h_conn_lbl, "● Підключено");
        lv_obj_set_style_text_color(h_conn_lbl, lv_color_hex(COL_GREEN), 0);
    } else if(h_conn_ok == 0) {
        lv_label_set_text(h_conn_lbl, "Немає зв'язку");
        lv_obj_set_style_text_color(h_conn_lbl, lv_color_hex(0xE5534B), 0);
    } else {
        lv_label_set_text(h_conn_lbl, "Підключення...");
        lv_obj_set_style_text_color(h_conn_lbl, lv_color_hex(COL_GRAY_TEXT), 0);
    }
    if(w.ok && w.ssid[0]) lv_label_set_text(h_wifi_lbl, w.ssid);
    else lv_label_set_text(h_wifi_lbl, "—");
    uint32_t sec_col = is_dark ? COL_GRAY_TEXT : COL_WHITE;
    lv_obj_set_style_text_color(h_wifi_icon, lv_color_hex(sec_col), 0);
    lv_obj_set_style_text_color(h_wifi_lbl, lv_color_hex(sec_col), 0);

    if(h_ha_ver[0]) lv_label_set_text_fmt(h_haver_lbl, "HA: %s", h_ha_ver);
    else lv_label_set_text(h_haver_lbl, "HA: —");
    lv_obj_set_style_text_color(h_haver_lbl, lv_color_hex(sec_col), 0);
    if(h_ha_update_on) lv_obj_remove_flag(h_update_icon, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(h_update_icon, LV_OBJ_FLAG_HIDDEN);

    /* curtain card */
    ui_update_curtain();

    /* TV card */
    if(h_tv_on < 0) {
        lv_label_set_text(h_tv_status, "—");
        lv_obj_set_style_text_color(h_tv_icon, lv_color_hex(COL_GRAY_TEXT), 0);
        lv_obj_remove_state(h_tv_sw, LV_STATE_CHECKED);
    } else {
        lv_label_set_text(h_tv_status, h_tv_on ? "Увімкнено" : "Вимкнено");
        lv_obj_set_style_text_color(h_tv_icon, lv_color_hex(h_tv_on ? COL_BLUE : COL_GRAY_TEXT), 0);
        if(h_tv_on) lv_obj_add_state(h_tv_sw, LV_STATE_CHECKED);
        else lv_obj_remove_state(h_tv_sw, LV_STATE_CHECKED);
    }

    /* climate card */
    if(isnan(h_clim_cur)) lv_label_set_text(h_clim_cur_lbl, "--°C");
    else lv_label_set_text_fmt(h_clim_cur_lbl, "%.1f°C", (double)h_clim_cur);
    if(isnan(h_clim_target)) lv_label_set_text(h_clim_target_lbl, "Цільова: --°C");
    else lv_label_set_text_fmt(h_clim_target_lbl, "Цільова: %.1f°C", (double)h_clim_target);
    const char * rad_name = ENT("home_climate_label");
    lv_label_set_text(h_clim_rad_lbl, (rad_name && rad_name[0]) ? rad_name : "Радіатор");

    bool heating = strstr(h_clim_action, "heating") != NULL;
    bool cooling = strstr(h_clim_action, "cooling") != NULL;
    const char * work_icon = "\uE8AC";       /* сірий: вимкнено / очікування */
    uint32_t icon_col = COL_GRAY_TEXT;
    if(h_clim_mode != 2) {
        if(heating) { work_icon = "\uEA05"; icon_col = 0xE5484D; }        /* вогонь */
        else if(cooling) { work_icon = "\uEB3B"; icon_col = 0x4DA3FF; }   /* сніжинка */
    }
    lv_label_set_text(h_clim_icon, work_icon);
    lv_obj_set_style_text_color(h_clim_icon, lv_color_hex(icon_col), 0);
    for(int i = 0; i < 3; i++) house_mode_button_style(i, h_clim_mode == i);
    ui_update_boiler();

    h_ui_busy = false;
    ui_update_house_energy();
    ui_update_house_clock();
}

static void house_resync_ui(void)
{
    h_ui_busy = true;
    ui_update_house_lights();
    ui_update_house();
    h_ui_busy = false;
}

static void curtain_move(bool open)
{
    if(h_ui_busy || !ha_enabled) return;
    snprintf(curtain_state, sizeof curtain_state, "%s", open ? "opening" : "closing");
    ui_update_curtain();
    if(!house_service_entity("cover", open ? "open_cover" : "close_cover", CURTAIN_ENTITY, NULL)) {
        ha_refresh_curtain();
        ui_update_curtain();
    }
}

static void curtain_open_cb(lv_event_t * e) { (void)e; curtain_move(true); }
static void curtain_close_cb(lv_event_t * e) { (void)e; curtain_move(false); }

static void house_toggle_light_idx(int idx)
{
    if(idx < 0 || idx >= HOUSE_N_LIGHTS) return;
    char key[40]; snprintf(key, sizeof key, "home_light_%d_entity", idx + 1);
    const char * e = ENT(key);
    if(!e || !e[0]) return;
    int want = (h_lights_on[idx] == 1) ? 0 : 1;
    h_lights_on[idx] = want;
    h_lights_pend[idx] = want;
    h_lights_pend_until[idx] = lv_tick_get() + 8000u;
    house_resync_ui();
    if(!house_service_entity("light", want ? "turn_on" : "turn_off", e, NULL)) {
        h_lights_pend[idx] = -1;
        house_refresh_states();
        house_resync_ui();
    }
}

static void house_light_item_cb(lv_event_t * e)
{
    if(h_ui_busy) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    house_toggle_light_idx(idx);
}

static void house_light_sw_cb(lv_event_t * e)
{
    if(h_ui_busy) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    house_toggle_light_idx(idx);
}

static void house_lights_all(int want)
{
    int on = 0;
    int cfg = house_light_configured_count(&on);
    if(!cfg) return;
    if(want < 0) want = (on > 0) ? 0 : 1;
    uint32_t until = lv_tick_get() + 8000u;
    for(int i = 0; i < HOUSE_N_LIGHTS; i++) {
        char key[40]; snprintf(key, sizeof key, "home_light_%d_entity", i + 1);
        const char * e = ENT(key);
        if(!e || !e[0]) continue;
        h_lights_on[i] = want;
        h_lights_pend[i] = want;
        h_lights_pend_until[i] = until;
    }
    house_resync_ui();
    if(!house_lights_service_all(want)) {
        for(int i = 0; i < HOUSE_N_LIGHTS; i++) h_lights_pend[i] = -1;
        house_refresh_states();
        house_resync_ui();
    }
}

static void house_lights_all_sw_cb(lv_event_t * e)
{
    (void)e;
    if(h_ui_busy) return;
    int on = 0; house_light_configured_count(&on);
    house_lights_all(on > 0 ? 0 : 1);
}

static void house_curtain_card_cb(lv_event_t * e)
{
    (void)e;
    if(h_ui_busy || !curtain_overlay) return;
    house_close_timers_on_open_lights();
    ha_refresh_curtain();
    ui_update_curtain();
    open_overlay(curtain_overlay, close_curtain_timer);
}

static void house_tv_toggle(void)
{
    const char * e = ENT("home_tv");
    if(!e || !e[0]) return;
    int want = (h_tv_on == 1) ? 0 : 1;
    h_tv_on = want;
    h_tv_pend = want;
    h_tv_pend_until = lv_tick_get() + 8000u;
    house_resync_ui();
    if(!house_service_entity("switch", want ? "turn_on" : "turn_off", e, NULL)) {
        h_tv_pend = -1;
        house_refresh_states();
        house_resync_ui();
    }
}

static void house_tv_sw_cb(lv_event_t * e) { (void)e; if(h_ui_busy) return; house_tv_toggle(); }
static void house_tv_card_cb(lv_event_t * e) { (void)e; if(h_ui_busy) return; house_tv_toggle(); }

static void house_clim_step_cb(lv_event_t * e)
{
    if(h_ui_busy) return;
    const char * ce = ENT("home_climate");
    if(!ce || !ce[0]) return;
    int step = (int)(intptr_t)lv_event_get_user_data(e);
    float base = !isnan(h_clim_target) ? h_clim_target : h_clim_cur;
    if(isnan(base)) return;
    float nt = roundf((base + (float)step * 0.5f) * 2.0f) / 2.0f;
    if(nt < 5.0f) nt = 5.0f;
    if(nt > 35.0f) nt = 35.0f;
    h_clim_target = nt;
    h_clim_pend_target = nt;
    h_clim_pend_target_until = lv_tick_get() + 8000u;
    house_resync_ui();
    char extra[64]; snprintf(extra, sizeof extra, "\"temperature\":%.1f", (double)nt);
    if(!house_service_entity("climate", "set_temperature", ce, extra)) {
        h_clim_pend_target = NAN;
        house_refresh_states();
        house_resync_ui();
    }
}

static void house_clim_mode_cb(lv_event_t * e)
{
    if(h_ui_busy) return;
    const char * ce = ENT("home_climate");
    if(!ce || !ce[0]) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if(idx < 0 || idx > 2) return;
    const char * mode = idx == 0 ? "heat" : (idx == 1 ? "cool" : "off");
    h_clim_mode = idx;
    h_clim_pend_mode = idx;
    h_clim_pend_mode_until = lv_tick_get() + 8000u;
    house_resync_ui();
    char extra[64]; snprintf(extra, sizeof extra, "\"hvac_mode\":\"%s\"", mode);
    if(!house_service_entity("climate", "set_hvac_mode", ce, extra)) {
        h_clim_pend_mode = -1;
        house_refresh_states();
        house_resync_ui();
    }
}

static void house_boiler_step_cb(lv_event_t * e)
{
    if(h_ui_busy) return;
    const char * be = ENT("home_boiler");
    if(!be || !be[0]) return;
    int step = (int)(intptr_t)lv_event_get_user_data(e);
    float base = (h_boiler_target == h_boiler_target) ? h_boiler_target : 60.0f;
    float nt = roundf((base + (float)step * 5.0f) / 5.0f) * 5.0f;
    if(nt < 50.0f) nt = 50.0f;
    if(nt > 70.0f) nt = 70.0f;
    h_boiler_target = nt;
    h_boiler_pend_target = nt;
    h_boiler_pend_target_until = lv_tick_get() + 8000u;
    house_resync_ui();
    char extra[64]; snprintf(extra, sizeof extra, "\"temperature\":%.0f", (double)nt);
    if(!house_service_entity("water_heater", "set_temperature", be, extra)) {
        h_boiler_pend_target = NAN;
        house_refresh_states();
        house_resync_ui();
    }
}

static void house_boiler_mode_cb(lv_event_t * e)
{
    if(h_ui_busy) return;
    const char * be = ENT("home_boiler");
    if(!be || !be[0]) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if(idx < 0 || idx >= 4) return;
    h_boiler_mode = idx;
    h_boiler_pend_mode = idx;
    h_boiler_pend_mode_until = lv_tick_get() + 8000u;
    house_resync_ui();
    char extra[80]; snprintf(extra, sizeof extra, "\"operation_mode\":\"%s\"", h_boiler_mode_key[idx]);
    if(!house_service_entity("water_heater", "set_operation_mode", be, extra)) {
        h_boiler_pend_mode = -1;
        house_refresh_states();
        house_resync_ui();
    }
}

static void house_apply_theme(bool dark)
{
    if(h_card_clim) {
        ui_update_house();
        for(int i = 0; i < 3; i++) house_mode_button_style(i, h_clim_mode == i);
        lv_obj_t * btns[2] = {h_clim_btn_minus, h_clim_btn_plus};
        for(int i = 0; i < 2; i++) {
            if(btns[i] && lv_obj_get_child_count(btns[i]) > 0)
                lv_obj_set_style_text_color(lv_obj_get_child(btns[i], 0), lv_color_hex(dark ? COL_WHITE : COL_BLACK), 0);
        }
    }
    if(h_card_boiler) {
        ui_update_boiler();
        for(int i = 0; i < 4; i++) house_boiler_mode_button_style(i, h_boiler_mode == i);
        lv_obj_t * btns[2] = {h_boiler_btn_minus, h_boiler_btn_plus};
        for(int i = 0; i < 2; i++) {
            if(btns[i] && lv_obj_get_child_count(btns[i]) > 0)
                lv_obj_set_style_text_color(lv_obj_get_child(btns[i], 0), lv_color_hex(dark ? COL_WHITE : COL_BLACK), 0);
        }
    }
    if(h_time_lbl) lv_obj_set_style_text_color(h_time_lbl, lv_color_hex(COL_WHITE), 0);
    if(h_date_lbl) lv_obj_set_style_text_color(h_date_lbl, lv_color_hex(COL_WHITE), 0);
    for(int i = 0; i < 24; i++)
        if(h_en_bar[i]) lv_obj_set_style_bg_color(h_en_bar[i], lv_color_hex(dark ? 0x22C55E : COL_GREEN), 0);
}

static lv_obj_t * house_small_btn(lv_obj_t * parent, int x, int y, int w, int h, const char * text, lv_event_cb_t cb, void * ud)
{
    lv_obj_t * b = lv_obj_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, 16, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(is_dark ? COL_PILL_BG_D : COL_WHITE), 0);
    lv_obj_set_style_bg_opa(b, window_opa_for(is_dark), 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(b, 6);
    lv_obj_t * l = mk_label(b, f_label, COL_WHITE, text);
    lv_obj_center(l);
    if(cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
    return b;
}

static lv_obj_t * house_row_box(lv_obj_t * parent, int x, int y, int w, int h)
{
    lv_obj_t * b = lv_obj_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2A3038), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
    return b;
}

static lv_obj_t * curtain_action_btn(lv_obj_t * parent, int x, int y, int w, int h,
                                     const char * icon, const char * text, lv_event_cb_t cb)
{
    lv_obj_t * b = ov_card(parent, x, y, w, h);
    h_home_card(b);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(b, 6);
    lv_obj_t * ic = mk_label(b, f_icons, COL_BLUE, icon);
    lv_obj_set_pos(ic, 16, (h - 44) / 2);
    lv_obj_set_width(ic, 54);
    lv_obj_t * tx = mk_label(b, f_label, COL_WHITE, text);
    lv_obj_set_pos(tx, 78, (h - 30) / 2);
    lv_obj_set_width(tx, w - 88);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    return ic;
}

static void build_curtain_overlay(lv_obj_t * scr)
{
    curtain_overlay = overlay_base(scr);
    overlay_back_bar(curtain_overlay, "Назад", &curtain_back_btn_lbl);
    lv_obj_t * scene = ov_card(curtain_overlay, 8, 60, 464, 360);
    h_home_card(scene);
    curtain_title_lbl = mk_label(scene, f_assist_sub, COL_WHITE,
                                 "Штори у вітальні · зачинені · 0%");
    lv_obj_set_pos(curtain_title_lbl, 8, 10);
    lv_obj_set_width(curtain_title_lbl, 448);
    lv_label_set_long_mode(curtain_title_lbl, LV_LABEL_LONG_CLIP);
    curtain_make_window(scene, 72, 48, 320, 216, &curtain_scene);

    curtain_open_icon = curtain_action_btn(scene, 4, 280, 224, 66, "\uEC1E", "Відкрити", curtain_open_cb);
    curtain_close_icon = curtain_action_btn(scene, 236, 280, 224, 66, "\uEC1D", "Закрити", curtain_close_cb);

    close_curtain_timer = lv_timer_create(close_timer_cb, 15000, curtain_overlay);
    lv_timer_pause(close_curtain_timer);
    ui_update_curtain();
}

static void build_house_pages(lv_obj_t * scr)
{
    /* ---- Home page overlay: custom header (back + HA logo + status + time) ---- */
    house_overlay = overlay_base(scr);
    /* status block: HA-alt logo on the left, compact status lines, clock/date on the right */
    memset(&home_logo_dsc, 0, sizeof home_logo_dsc);
    home_logo_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    home_logo_dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    home_logo_dsc.header.w = HOME_LOGO_W;
    home_logo_dsc.header.h = HOME_LOGO_H;
    home_logo_dsc.header.stride = HOME_LOGO_W * 4;
    home_logo_dsc.data_size = sizeof(home_logo_map);
    home_logo_dsc.data = home_logo_map;
    lv_obj_t * hlogo = lv_image_create(house_overlay);
    lv_image_set_src(hlogo, &home_logo_dsc);
    lv_obj_set_pos(hlogo, 11, 69);

    lv_obj_t * hrow = house_row_box(house_overlay, 84, 70, 264, 24);
    lv_obj_set_style_pad_column(hrow, 5, 0);
    lv_obj_set_flex_flow(hrow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hrow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    h_conn_lbl = mk_label(hrow, f_state, COL_GRAY_TEXT, "Підключення...");
    h_wifi_icon = mk_label(hrow, f_icons_small, COL_GRAY_TEXT, "\uE63E");
    h_wifi_lbl = mk_label(hrow, f_state, COL_GRAY_TEXT, "—");
    lv_obj_set_width(h_wifi_lbl, 110);
    lv_label_set_long_mode(h_wifi_lbl, LV_LABEL_LONG_DOT);
    h_haver_lbl = mk_label(house_overlay, f_state, COL_GRAY_TEXT, "HA: —");
    lv_obj_set_pos(h_haver_lbl, 84, 102);
    h_update_icon = mk_label(house_overlay, f_icons_small, 0xF5A623, "\uE923");
    lv_obj_set_pos(h_update_icon, 204, 98);
    lv_obj_add_flag(h_update_icon, LV_OBJ_FLAG_HIDDEN);

    h_time_lbl = mk_label(house_overlay, f_value, COL_WHITE, "--:--");
    lv_obj_align(h_time_lbl, LV_ALIGN_TOP_RIGHT, -12, 70);
    h_date_lbl = mk_label(house_overlay, f_state, COL_WHITE, "");
    lv_obj_align(h_date_lbl, LV_ALIGN_TOP_RIGHT, -12, 108);

    lv_obj_t * hback_lbl = NULL;
    overlay_back_bar(house_overlay, "Назад", &hback_lbl);
    (void)hback_lbl;

    /* weather card */
    lv_obj_t * cw = ov_card(house_overlay, 8, 146, 464, 152);
    h_home_card(cw);
    h_weather_icon = mk_label(cw, f_weather_icon, COL_WHITE, "\uE2BD");
    lv_obj_align(h_weather_icon, LV_ALIGN_LEFT_MID, 14, -14);
    h_weather_temp = mk_label(cw, f_weather_temp, COL_WHITE, "--");
    lv_obj_align(h_weather_temp, LV_ALIGN_LEFT_MID, 104, -12);
    h_weather_cond = mk_label(cw, f_label, COL_GRAY_TEXT, "");
    lv_obj_align(h_weather_cond, LV_ALIGN_LEFT_MID, 16, 44);
    lv_obj_set_width(h_weather_cond, 264);
    lv_label_set_long_mode(h_weather_cond, LV_LABEL_LONG_DOT);
    h_fc_title = mk_label(cw, f_state, COL_GRAY_TEXT, "Прогноз на 3 дні");
    lv_obj_set_width(h_fc_title, 164);
    lv_obj_set_style_text_align(h_fc_title, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(h_fc_title, LV_ALIGN_RIGHT_MID, -8, -44);
    for(int i = 0; i < 3; i++) {
        int yoff = -15 + i * 28;
        h_fc_day[i] = mk_label(cw, f_state, COL_WHITE, "--");
        lv_obj_set_width(h_fc_day[i], 38);
        lv_obj_set_style_text_align(h_fc_day[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(h_fc_day[i], LV_ALIGN_RIGHT_MID, -78, yoff);
        h_fc_icon[i] = mk_label(cw, f_icons_small, COL_WHITE, "");
        lv_obj_set_width(h_fc_icon[i], 26);
        lv_obj_set_style_text_align(h_fc_icon[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(h_fc_icon[i], LV_ALIGN_RIGHT_MID, -46, yoff);
        h_fc_temp[i] = mk_label(cw, f_small_mode, COL_WHITE, "--");
        lv_obj_set_width(h_fc_temp[i], 36);
        lv_obj_set_style_text_align(h_fc_temp[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(h_fc_temp[i], LV_ALIGN_RIGHT_MID, -8, yoff);
    }

    /* quick toggle cards */
    h_card_curtain = ov_card(house_overlay, 8, 306, 228, 94);
    h_home_card(h_card_curtain);
    lv_obj_add_flag(h_card_curtain, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(h_card_curtain, house_curtain_card_cb, LV_EVENT_CLICKED, NULL);
    curtain_make_icon(h_card_curtain, 10, 26, 52);
    lv_obj_t * ctitle = mk_label(h_card_curtain, f_label, COL_WHITE, "Штори");
    lv_obj_set_pos(ctitle, 78, 10);
    h_curtain_status = mk_label(h_card_curtain, f_state, COL_GRAY_TEXT, "—");
    lv_obj_set_pos(h_curtain_status, 78, 42);
    lv_obj_set_width(h_curtain_status, 120);
    lv_label_set_long_mode(h_curtain_status, LV_LABEL_LONG_DOT);

    h_card_tv = ov_card(house_overlay, 244, 306, 228, 94);
    h_home_card(h_card_tv);
    lv_obj_add_flag(h_card_tv, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(h_card_tv, house_tv_card_cb, LV_EVENT_CLICKED, NULL);
    h_tv_icon = mk_label(h_card_tv, f_icons, COL_GRAY_TEXT, "\uE333");
    lv_obj_set_pos(h_tv_icon, 14, 15);
    lv_obj_t * tvtitle = mk_label(h_card_tv, f_label, COL_WHITE, "ТВ");
    lv_obj_set_pos(tvtitle, 62, 12);
    h_tv_status = mk_label(h_card_tv, f_state, COL_GRAY_TEXT, "—");
    lv_obj_set_pos(h_tv_status, 16, 58);
    h_tv_sw = home_switch_create(h_card_tv, 166, 12, house_tv_sw_cb, NULL);

    /* climate card */
    h_card_clim = ov_card(house_overlay, 8, 408, 464, 190);
    h_home_card(h_card_clim);
    h_clim_rad_lbl = mk_label(h_card_clim, f_state, COL_GRAY_TEXT, "Радіатор");
    lv_obj_set_pos(h_clim_rad_lbl, 16, 8);
    lv_obj_set_width(h_clim_rad_lbl, 280);
    lv_obj_set_style_text_align(h_clim_rad_lbl, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_long_mode(h_clim_rad_lbl, LV_LABEL_LONG_DOT);

    h_clim_cur_lbl = mk_label(h_card_clim, f_value_big, COL_WHITE, "--°C");
    lv_obj_set_pos(h_clim_cur_lbl, 16, 36);

    h_clim_target_lbl = mk_label(h_card_clim, f_small_mode, COL_WHITE, "Цільова: --°C");
    lv_obj_set_pos(h_clim_target_lbl, 16, 86);
    h_clim_btn_minus = house_small_btn(h_card_clim, 212, 82, 38, 36, "−", house_clim_step_cb, (void *)(intptr_t)-1);
    h_clim_btn_plus  = house_small_btn(h_card_clim, 256, 82, 38, 36, "+", house_clim_step_cb, (void *)(intptr_t)1);

    h_clim_icon = mk_label(h_card_clim, f_icons_large, COL_GRAY_TEXT, "\uE8AC");
    lv_obj_set_pos(h_clim_icon, 400, 18);

    const char * mlabels[3] = {"Обігрів", "Охолодження", "Вимк."};
    for(int i = 0; i < 3; i++) {
        int bx = (i == 0) ? 16 : (i == 1 ? 160 : 308);
        int bw = (i == 0) ? 136 : (i == 1 ? 140 : 140);
        h_clim_mode_btn[i] = lv_obj_create(h_card_clim);
        lv_obj_set_pos(h_clim_mode_btn[i], bx, 132);
        lv_obj_set_size(h_clim_mode_btn[i], bw, 42);
        lv_obj_set_style_radius(h_clim_mode_btn[i], 14, 0);
        lv_obj_set_style_border_width(h_clim_mode_btn[i], 0, 0);
        lv_obj_set_style_shadow_width(h_clim_mode_btn[i], 0, 0);
        lv_obj_set_style_bg_color(h_clim_mode_btn[i], lv_color_hex(0x2A3038), 0);
        lv_obj_set_style_bg_opa(h_clim_mode_btn[i], 160, 0);
        lv_obj_set_style_pad_all(h_clim_mode_btn[i], 0, 0);
        lv_obj_remove_flag(h_clim_mode_btn[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(h_clim_mode_btn[i], LV_OBJ_FLAG_CLICKABLE);
        h_clim_mode_lbl[i] = mk_label(h_clim_mode_btn[i], f_state, COL_WHITE, mlabels[i]);
        lv_obj_center(h_clim_mode_lbl[i]);
        lv_obj_add_event_cb(h_clim_mode_btn[i], house_clim_mode_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        house_mode_button_style(i, false);
    }

    /* boiler card */
    h_card_boiler = ov_card(house_overlay, 8, 604, 464, 240);
    h_home_card(h_card_boiler);
    lv_obj_t * btitle = mk_label(h_card_boiler, f_label, COL_WHITE, "Бойлер");
    lv_obj_set_pos(btitle, 16, 6);
    h_boiler_state_lbl = mk_label(h_card_boiler, f_state, COL_GRAY_TEXT, "—");
    lv_obj_set_width(h_boiler_state_lbl, 140);
    lv_obj_set_style_text_align(h_boiler_state_lbl, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(h_boiler_state_lbl, LV_ALIGN_TOP_RIGHT, -72, 10);
    h_boiler_icon = mk_label(h_card_boiler, f_icons_large, COL_GRAY_TEXT, "\uE284");
    lv_obj_set_pos(h_boiler_icon, 400, 8);

    h_boiler_target_lbl = mk_label(h_card_boiler, f_value_big, COL_WHITE, "--°C");
    lv_obj_set_pos(h_boiler_target_lbl, 16, 38);
    lv_obj_set_width(h_boiler_target_lbl, 126);
    h_boiler_btn_minus = house_small_btn(h_card_boiler, 150, 42, 38, 36, "−", house_boiler_step_cb, (void *)(intptr_t)-1);
    h_boiler_btn_plus  = house_small_btn(h_card_boiler, 194, 42, 38, 36, "+", house_boiler_step_cb, (void *)(intptr_t)1);
    lv_obj_t * bstep = mk_label(h_card_boiler, f_state, COL_GRAY_TEXT, "крок 5°C · 50–70");
    lv_obj_set_pos(bstep, 244, 50);

    for(int i = 0; i < 4; i++) {
        int bx = 16 + i * 110;
        h_boiler_mode_btn[i] = lv_obj_create(h_card_boiler);
        lv_obj_set_pos(h_boiler_mode_btn[i], bx, 94);
        lv_obj_set_size(h_boiler_mode_btn[i], 102, 34);
        lv_obj_set_style_radius(h_boiler_mode_btn[i], 13, 0);
        lv_obj_set_style_border_width(h_boiler_mode_btn[i], 0, 0);
        lv_obj_set_style_shadow_width(h_boiler_mode_btn[i], 0, 0);
        lv_obj_set_style_bg_color(h_boiler_mode_btn[i], lv_color_hex(0x2A3038), 0);
        lv_obj_set_style_bg_opa(h_boiler_mode_btn[i], 160, 0);
        lv_obj_set_style_pad_all(h_boiler_mode_btn[i], 0, 0);
        lv_obj_remove_flag(h_boiler_mode_btn[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(h_boiler_mode_btn[i], LV_OBJ_FLAG_CLICKABLE);
        h_boiler_mode_lbl[i] = mk_label(h_boiler_mode_btn[i], f_state, COL_WHITE, h_boiler_mode_name[i]);
        lv_obj_center(h_boiler_mode_lbl[i]);
        lv_obj_add_event_cb(h_boiler_mode_btn[i], house_boiler_mode_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        house_boiler_mode_button_style(i, false);
    }

    lv_obj_t * btrack = lv_obj_create(h_card_boiler);
    lv_obj_set_pos(btrack, 16, 140);
    lv_obj_set_size(btrack, 416, 4);
    lv_obj_set_style_radius(btrack, 2, 0);
    lv_obj_set_style_bg_color(btrack, lv_color_hex(0x3A4250), 0);
    lv_obj_set_style_bg_opa(btrack, 150, 0);
    lv_obj_set_style_border_width(btrack, 0, 0);
    lv_obj_set_style_pad_all(btrack, 0, 0);
    lv_obj_remove_flag(btrack, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(btrack, LV_OBJ_FLAG_CLICKABLE);
    h_boiler_scale_fill = lv_obj_create(h_card_boiler);
    lv_obj_set_pos(h_boiler_scale_fill, 16, 140);
    lv_obj_set_size(h_boiler_scale_fill, 0, 4);
    lv_obj_set_style_radius(h_boiler_scale_fill, 2, 0);
    lv_obj_set_style_bg_color(h_boiler_scale_fill, lv_color_hex(COL_BLUE), 0);
    lv_obj_set_style_bg_opa(h_boiler_scale_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(h_boiler_scale_fill, 0, 0);
    lv_obj_set_style_pad_all(h_boiler_scale_fill, 0, 0);
    lv_obj_remove_flag(h_boiler_scale_fill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(h_boiler_scale_fill, LV_OBJ_FLAG_CLICKABLE);
    h_boiler_scale_marker = lv_obj_create(h_card_boiler);
    lv_obj_set_pos(h_boiler_scale_marker, 218, 134);
    lv_obj_set_size(h_boiler_scale_marker, 12, 12);
    lv_obj_set_style_radius(h_boiler_scale_marker, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(h_boiler_scale_marker, lv_color_hex(COL_WHITE), 0);
    lv_obj_set_style_bg_opa(h_boiler_scale_marker, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(h_boiler_scale_marker, lv_color_hex(COL_BLUE), 0);
    lv_obj_set_style_border_width(h_boiler_scale_marker, 2, 0);
    lv_obj_set_style_pad_all(h_boiler_scale_marker, 0, 0);
    lv_obj_remove_flag(h_boiler_scale_marker, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(h_boiler_scale_marker, LV_OBJ_FLAG_HIDDEN);
    static const char * const bscale_labels[5] = {"50", "55", "60", "65", "70"};
    for(int i = 0; i < 5; i++) {
        lv_obj_t * tick = lv_obj_create(h_card_boiler);
        lv_obj_set_pos(tick, 16 + i * 104 - 1, 136);
        lv_obj_set_size(tick, 2, 8);
        lv_obj_set_style_bg_color(tick, lv_color_hex(0x3A4250), 0);
        lv_obj_set_style_bg_opa(tick, 150, 0);
        lv_obj_set_style_border_width(tick, 0, 0);
        lv_obj_set_style_pad_all(tick, 0, 0);
        lv_obj_remove_flag(tick, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(tick, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t * bl = mk_label(h_card_boiler, f_state, COL_GRAY_TEXT, bscale_labels[i]);
        lv_obj_set_pos(bl, 16 + i * 104, 154);
        lv_obj_set_width(bl, 32);
        lv_obj_set_style_text_align(bl, LV_TEXT_ALIGN_CENTER, 0);
    }

    h_boiler_warm_lbl = mk_label(h_card_boiler, f_state, COL_GRAY_TEXT, "Нагріто води:");
    lv_obj_set_pos(h_boiler_warm_lbl, 16, 192);
    lv_obj_set_width(h_boiler_warm_lbl, 112);
    h_boiler_warm_val = mk_label(h_card_boiler, f_small_bold, COL_WHITE, "-- L");
    lv_obj_set_pos(h_boiler_warm_val, 130, 188);
    lv_obj_set_width(h_boiler_warm_val, 94);
    lv_obj_t * bt = mk_label(h_card_boiler, f_state, COL_GRAY_TEXT, "Залишилось:");
    lv_obj_set_pos(bt, 230, 192);
    lv_obj_set_width(bt, 112);
    lv_label_set_long_mode(bt, LV_LABEL_LONG_CLIP);
    h_boiler_time_val = mk_label(h_card_boiler, f_small_bold, COL_WHITE, "--");
    lv_obj_set_pos(h_boiler_time_val, 344, 188);
    lv_obj_set_width(h_boiler_time_val, 90);
    ui_update_boiler();

    /* energy graph moved to the Електрика page */

    /* ---- Lights list overlay ---- */
    home_lights_overlay = make_overlay(scr, "Світло", &home_lights_back_lbl, &lbl_home_lights_title);
    for(int i = 0; i < HOUSE_N_LIGHTS; i++) {
        int col = i % 2, row = i / 2;
        int cx = 8 + col * 236;
        int cy = 100 + row * 116;
        lv_obj_t * card = ov_card(home_lights_overlay, cx, cy, 228, 108);
        h_home_card(card);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, house_light_item_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        h_lights_card[i] = card;
        h_lights_icon[i] = mk_label(card, f_icons, COL_GRAY_TEXT, "\uE0F0");
        lv_obj_set_pos(h_lights_icon[i], 12, 14);
        h_lights_name[i] = mk_label(card, f_state, COL_WHITE, "");
        lv_obj_set_pos(h_lights_name[i], 56, 10);
        lv_obj_set_size(h_lights_name[i], 156, 42);
        lv_label_set_long_mode(h_lights_name[i], LV_LABEL_LONG_DOT);
        h_lights_status[i] = mk_label(card, f_state, COL_GRAY_TEXT, "");
        lv_obj_set_pos(h_lights_status[i], 14, 64);
        h_lights_sw[i] = home_switch_create(card, 164, 62, house_light_sw_cb, (void *)(intptr_t)i);
    }
    for(int i = 0; i < HOUSE_N_LIGHTS; i++) {
        h_lights_on[i] = -1; h_lights_pend[i] = -1; h_lights_pend_until[i] = 0;
    }
    build_curtain_overlay(scr);
    ui_update_house_weather();
    ui_update_house_energy();
    ui_update_house_clock();
    house_apply_theme(is_dark);
}

/* ---- Сторінка «Світло»: конструктори карток ---- */
static lv_obj_t * lp_dim_card(lv_obj_t * parent, int x, int y, int w, int h, int idx)
{
    lv_obj_t * card = ov_card(parent, x, y, w, h);
    lp_card[idx] = card;
    lp_icon[idx] = mk_label(card, f_icons, COL_GRAY_TEXT, "\uE0F0");
    lv_obj_set_pos(lp_icon[idx], 14, 14);
    lp_name_lbl[idx] = mk_label(card, f_label, COL_WHITE, lp_title(idx));
    lv_obj_set_pos(lp_name_lbl[idx], 60, 8);
    lv_obj_set_width(lp_name_lbl[idx], w - 60 - 90);
    lv_label_set_long_mode(lp_name_lbl[idx], LV_LABEL_LONG_DOT);
    lv_obj_add_flag(lp_name_lbl[idx], LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(lp_name_lbl[idx], light_item_cb, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
    lp_sw[idx] = home_switch_create(card, w - 64, 12, light_sw_cb, (void *)(intptr_t)idx);
    lp_pct_lbl[idx] = mk_label(card, f_small_mode, COL_WHITE, "0%");
    lv_obj_set_pos(lp_pct_lbl[idx], 60, 34);
    lv_obj_set_width(lp_pct_lbl[idx], 80);

    lv_obj_t * sl = lv_slider_create(card);
    lp_slider[idx] = sl;
    lv_obj_set_pos(sl, 24, h - 40);
    lv_obj_set_size(sl, w - 48, 16);
    lv_slider_set_range(sl, 0, 100);
    lv_slider_set_value(sl, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sl, lv_color_hex(COL_GRAY_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, lv_color_hex(COL_ORANGE), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, lv_color_hex(COL_ORANGE), LV_PART_KNOB);
    lv_obj_set_ext_click_area(sl, 18);
    lv_obj_add_event_cb(sl, light_bright_cb, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)idx);
    lv_obj_add_event_cb(sl, light_bright_cb, LV_EVENT_RELEASED, (void *)(intptr_t)idx);
    return card;
}

static lv_obj_t * lp_switch_card(lv_obj_t * parent, int x, int y, int w, int h, int idx, bool full)
{
    lv_obj_t * card = ov_card(parent, x, y, w, h);
    lp_card[idx] = card;
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, light_item_cb, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
    lp_icon[idx] = mk_label(card, f_icons, COL_GRAY_TEXT, "\uE0F0");
    if(full) {
        lv_obj_set_pos(lp_icon[idx], 14, 22);
        lp_name_lbl[idx] = mk_label(card, f_label, COL_WHITE, lp_title(idx));
        lv_obj_set_pos(lp_name_lbl[idx], 62, 12);
        lv_obj_set_width(lp_name_lbl[idx], w - 62 - 90);
        lp_status[idx] = mk_label(card, f_state, COL_GRAY_TEXT, "…");
        lv_obj_set_pos(lp_status[idx], 64, 46);
        lp_sw[idx] = home_switch_create(card, w - 64, (h - 28) / 2, light_sw_cb, (void *)(intptr_t)idx);
    } else {
        lv_obj_set_pos(lp_icon[idx], 12, 12);
        lp_name_lbl[idx] = mk_label(card, f_state, COL_WHITE, lp_title(idx));
        lv_obj_set_pos(lp_name_lbl[idx], 54, 8);
        lv_obj_set_size(lp_name_lbl[idx], w - 54 - 14, 42);
        lv_label_set_long_mode(lp_name_lbl[idx], LV_LABEL_LONG_DOT);
        lp_status[idx] = mk_label(card, f_state, COL_GRAY_TEXT, "…");
        lv_obj_set_pos(lp_status[idx], 14, 56);
        lp_sw[idx] = home_switch_create(card, w - 64, h - 36, light_sw_cb, (void *)(intptr_t)idx);
    }
    return card;
}

static lv_obj_t * lp_sensor_card(lv_obj_t * parent, int x, int y, int w, int h)
{
    lv_obj_t * card = ov_card(parent, x, y, w, h);
    lv_obj_t * ti = mk_label(card, f_icons_small, 0xF5A623, "\uE1FF");
    lv_obj_set_pos(ti, 14, 12);
    lp_sensor_temp_lbl = mk_label(card, f_label, COL_WHITE, "—");
    lv_obj_set_pos(lp_sensor_temp_lbl, 48, 6);
    lv_obj_t * hi = mk_label(card, f_icons_small, 0x4DA3FF, "\uE798");
    lv_obj_set_pos(hi, 14, 46);
    lp_sensor_hum_lbl = mk_label(card, f_label, COL_WHITE, "—");
    lv_obj_set_pos(lp_sensor_hum_lbl, 48, 40);
    return card;
}

static void build_overlays(lv_obj_t * scr)
{
    /* ===== BMS ===== */
    battery_overlay = make_overlay(scr, "Статистика BMS", &bms_back_btn_lbl, &lbl_bms_title);

    ov_card_cap = ov_card(battery_overlay, 8, 108, 464, 192);
    arc_bms_rem = lv_arc_create(ov_card_cap);
    lv_obj_set_size(arc_bms_rem, 156, 156);
    lv_obj_align(arc_bms_rem, LV_ALIGN_CENTER, 0, -4);
    lv_arc_set_bg_angles(arc_bms_rem, 135, 45);
    lv_arc_set_angles(arc_bms_rem, 135, 45);
    lv_arc_set_range(arc_bms_rem, 0, 100);
    lv_arc_set_value(arc_bms_rem, 0);
    lv_obj_set_style_arc_width(arc_bms_rem, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc_bms_rem, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc_bms_rem, lv_color_hex(COL_GREEN), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(arc_bms_rem, LV_OPA_TRANSP, LV_PART_KNOB);
    lbl_bms_rem = mk_label(arc_bms_rem, f_value, COL_WHITE, "--");
    lv_obj_align(lbl_bms_rem, LV_ALIGN_CENTER, 0, -16);
    lbl_bms_ah_unit = mk_label(arc_bms_rem, f_small, COL_WHITE, "А/г");
    lv_obj_align(lbl_bms_ah_unit, LV_ALIGN_CENTER, 0, 24);

    ov_card_p1 = ov_card(battery_overlay, 8, 316, 224, 124);
    lbl_bms_volts = mk_label(ov_card_p1, f_small, COL_WHITE, "Напруга: -- В");
    lv_obj_set_pos(lbl_bms_volts, 8, 14);
    lbl_bms_cycles = mk_label(ov_card_p1, f_small, COL_WHITE, "Цикли: --");
    lv_obj_set_pos(lbl_bms_cycles, 8, 78);

    ov_card_p2 = ov_card(battery_overlay, 248, 316, 224, 124);
    lbl_bms_max_cell = mk_label(ov_card_p2, f_small, COL_WHITE, "Макс: -- В");
    lv_obj_set_pos(lbl_bms_max_cell, 8, 14);
    lbl_bms_min_cell = mk_label(ov_card_p2, f_small, COL_WHITE, "Мін: -- В");
    lv_obj_set_pos(lbl_bms_min_cell, 8, 78);

    ov_card_p3 = ov_card(battery_overlay, 8, 456, 464, 108);
    lbl_bms_avg_cell = mk_label(ov_card_p3, f_small, COL_WHITE, "Серед.: -- В");
    lv_obj_set_pos(lbl_bms_avg_cell, 8, 30);
    lbl_bms_delta = mk_label(ov_card_p3, f_small, COL_WHITE, "Дельта: -- В");
    lv_obj_set_pos(lbl_bms_delta, 232, 30);

    ov_card_status = ov_card(battery_overlay, 8, 580, 464, 132);
    lbl_bms_prot = mk_label(ov_card_status, f_small, COL_WHITE, "BMS: --");
    lv_obj_set_pos(lbl_bms_prot, 8, 16);
    lv_obj_set_width(lbl_bms_prot, 448);
    lbl_bms_bal = mk_label(ov_card_status, f_small, COL_WHITE, "Балансування: -");
    lv_obj_set_pos(lbl_bms_bal, 8, 80);
    lv_obj_set_width(lbl_bms_bal, 448);

    /* ===== HOME POWER ===== */
    home_power_overlay = make_overlay(scr, "Електрика", &home_back_btn_lbl, &lbl_home_title);

    ov_card_h_p1 = ov_plain(home_power_overlay, 8, 56, 464, 132);
    lv_obj_t * l1 = mk_label(ov_card_h_p1, f_small, COL_OFFWHITE, "Загальний вхід");
    lv_obj_set_pos(l1, 8, 4);
    arc_gr2pw = mk_arc(ov_card_h_p1, 8, 44, 72, COL_GREEN);
    lbl_gr2pw_icon = mk_label(ov_card_h_p1, f_icons_large, COL_WHITE, "\uE63C");
    lv_obj_align_to(lbl_gr2pw_icon, arc_gr2pw, LV_ALIGN_CENTER, 0, 0);
    lbl_gr2pw_val = mk_label(ov_card_h_p1, f_value, COL_OFFWHITE, "-- Вт");
    lv_obj_set_pos(lbl_gr2pw_val, 92, 52);
    lbl_gr2pw_unavail = mk_label(ov_card_h_p1, f_icons_huge, COL_OFFWHITE, "\uE646");
    lv_obj_set_pos(lbl_gr2pw_unavail, 8, 44);
    lv_obj_set_size(lbl_gr2pw_unavail, 220, 72);
    lv_obj_set_style_text_align(lbl_gr2pw_unavail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(lbl_gr2pw_unavail, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t * l2 = mk_label(ov_card_h_p1, f_small, COL_OFFWHITE, "Вхід в інвертор");
    lv_obj_set_pos(l2, 236, 4);
    arc_inv220 = mk_arc(ov_card_h_p1, 236, 44, 72, COL_GREEN);
    lbl_inv220_icon = mk_label(ov_card_h_p1, f_icons_large, COL_WHITE, "\uE56D");
    lv_obj_align_to(lbl_inv220_icon, arc_inv220, LV_ALIGN_CENTER, 0, 0);
    lbl_inv220_val = mk_label(ov_card_h_p1, f_value, COL_OFFWHITE, "-- Вт");
    lv_obj_set_pos(lbl_inv220_val, 320, 52);
    lbl_inv220_unavail = mk_label(ov_card_h_p1, f_icons_huge, COL_OFFWHITE, "\uE646");
    lv_obj_set_pos(lbl_inv220_unavail, 236, 44);
    lv_obj_set_size(lbl_inv220_unavail, 220, 72);
    lv_obj_set_style_text_align(lbl_inv220_unavail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(lbl_inv220_unavail, LV_OBJ_FLAG_HIDDEN);

    ov_card_h_volt = ov_plain(home_power_overlay, 8, 196, 464, 144);
    lv_obj_t * l3 = mk_label(ov_card_h_volt, f_small, COL_OFFWHITE, "Вхідна напруга");
    lv_obj_set_pos(l3, 8, 4);
    arc_gr2pw_volt = mk_arc(ov_card_h_volt, 8, 48, 80, COL_ORANGE);
    lv_obj_t * i1 = mk_label(arc_gr2pw_volt, f_icons, COL_ORANGE, "\uE88A");
    lv_obj_align(i1, LV_ALIGN_CENTER, 0, 0);
    lbl_gr2pw_volt = mk_label(ov_card_h_volt, f_value, COL_OFFWHITE, "-- В");
    lv_obj_set_pos(lbl_gr2pw_volt, 96, 72);
    lv_obj_t * l4 = mk_label(ov_card_h_volt, f_small, COL_OFFWHITE, "Напруга в будинку");
    lv_obj_set_pos(l4, 236, 4);
    arc_1din_volt = mk_arc(ov_card_h_volt, 236, 48, 80, COL_ORANGE);
    lv_obj_t * i2 = mk_label(arc_1din_volt, f_icons, COL_ORANGE, "\uE88A");
    lv_obj_align(i2, LV_ALIGN_CENTER, 0, 0);
    lbl_1din_volt = mk_label(ov_card_h_volt, f_value, COL_OFFWHITE, "-- В");
    lv_obj_set_pos(lbl_1din_volt, 324, 72);

    ov_card_h_p2 = ov_card(home_power_overlay, 8, 348, 464, 102);
    lbl_daily_en = mk_label(ov_card_h_p2, f_small, COL_WHITE, "Спожито за день:");
    lv_obj_set_pos(lbl_daily_en, 16, 10);
    lbl_daily_en_val = mk_label(ov_card_h_p2, f_small_bold, COL_WHITE, "-- кВ.год");
    lv_obj_set_pos(lbl_daily_en_val, 250, 10);
    lbl_monthly_en = mk_label(ov_card_h_p2, f_small, COL_WHITE, "Спожито за місяць:");
    lv_obj_set_pos(lbl_monthly_en, 16, 50);
    lbl_monthly_en_val = mk_label(ov_card_h_p2, f_small_bold, COL_WHITE, "-- кВ.год");
    lv_obj_set_pos(lbl_monthly_en_val, 250, 50);

    ov_card_h_p3 = ov_card(home_power_overlay, 8, 458, 464, 136);
    lbl_forecast_title = mk_label(ov_card_h_p3, f_label, COL_WHITE, "Прогноз споживання (кВ.год)");
    lv_obj_set_pos(lbl_forecast_title, 0, 4);
    lv_obj_set_width(lbl_forecast_title, 464);
    lv_obj_set_style_text_align(lbl_forecast_title, LV_TEXT_ALIGN_CENTER, 0);
    lbl_forecast_today_lbl = mk_label(ov_card_h_p3, f_small, COL_WHITE, "Сьогодні:");
    lv_obj_set_pos(lbl_forecast_today_lbl, 16, 46);
    lbl_forecast_today_val = mk_label(ov_card_h_p3, f_small_bold, COL_WHITE, "--.--");
    lv_obj_set_pos(lbl_forecast_today_val, 134, 46);
    lbl_forecast_sep = mk_label(ov_card_h_p3, f_small, COL_WHITE, "|");
    lv_obj_set_pos(lbl_forecast_sep, 225, 46);
    lbl_forecast_tomorrow_lbl = mk_label(ov_card_h_p3, f_small, COL_WHITE, "Завтра:");
    lv_obj_set_pos(lbl_forecast_tomorrow_lbl, 248, 46);
    lbl_forecast_tomorrow_val = mk_label(ov_card_h_p3, f_small_bold, COL_WHITE, "--.--");
    lv_obj_set_pos(lbl_forecast_tomorrow_val, 340, 46);
    lbl_forecast_row2 = mk_label(ov_card_h_p3, f_small, COL_WHITE, "За місяць всього:");
    lv_obj_set_pos(lbl_forecast_row2, 16, 94);
    lbl_forecast_row2_val = mk_label(ov_card_h_p3, f_small_bold, COL_WHITE, "--");
    lv_obj_set_pos(lbl_forecast_row2_val, 236, 94);

    /* energy graph at the bottom of Електрика */
    h_card_energy = ov_card(home_power_overlay, 8, 602, 464, 238);
    h_home_card(h_card_energy);
    lv_obj_t * en_icon = mk_label(h_card_energy, f_icons_small, 0xFACC15, "\uEA0B");
    lv_obj_set_pos(en_icon, 14, 12);
    lv_obj_t * en_title = mk_label(h_card_energy, f_label, COL_WHITE, "Споживання електроенергії");
    lv_obj_set_pos(en_title, 44, 6);
    lv_obj_set_width(en_title, 406);

    const int ptop = 78, pmid = 142, pbot = 206, px = 48, pw = 384;
    const int gy[3] = {ptop, pmid, pbot};
    for(int i = 0; i < 3; i++) {
        h_en_grid[i] = lv_obj_create(h_card_energy);
        lv_obj_set_pos(h_en_grid[i], px, gy[i]);
        lv_obj_set_size(h_en_grid[i], pw, 1);
        lv_obj_set_style_bg_color(h_en_grid[i], lv_color_hex(0x3A4250), 0);
        lv_obj_set_style_bg_opa(h_en_grid[i], 120, 0);
        lv_obj_set_style_border_width(h_en_grid[i], 0, 0);
        lv_obj_set_style_pad_all(h_en_grid[i], 0, 0);
        lv_obj_remove_flag(h_en_grid[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(h_en_grid[i], LV_OBJ_FLAG_CLICKABLE);
    }
    h_en_max_lbl = mk_label(h_card_energy, f_state, COL_GRAY_TEXT, "--");
    lv_obj_set_pos(h_en_max_lbl, 4, ptop - 10);
    lv_obj_set_width(h_en_max_lbl, 42);
    lv_obj_set_style_text_align(h_en_max_lbl, LV_TEXT_ALIGN_RIGHT, 0);
    h_en_mid_lbl = mk_label(h_card_energy, f_state, COL_GRAY_TEXT, "--");
    lv_obj_set_pos(h_en_mid_lbl, 4, pmid - 10);
    lv_obj_set_width(h_en_mid_lbl, 42);
    lv_obj_set_style_text_align(h_en_mid_lbl, LV_TEXT_ALIGN_RIGHT, 0);
    h_en_zero_lbl = mk_label(h_card_energy, f_state, COL_GRAY_TEXT, "0");
    lv_obj_set_pos(h_en_zero_lbl, 4, pbot - 10);
    lv_obj_set_width(h_en_zero_lbl, 42);
    lv_obj_set_style_text_align(h_en_zero_lbl, LV_TEXT_ALIGN_RIGHT, 0);
    for(int i = 0; i < 24; i++) {
        h_en_bar[i] = lv_obj_create(h_card_energy);
        lv_obj_set_style_radius(h_en_bar[i], 3, 0);
        lv_obj_set_style_bg_color(h_en_bar[i], lv_color_hex(0x22C55E), 0);
        lv_obj_set_style_bg_opa(h_en_bar[i], LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(h_en_bar[i], 0, 0);
        lv_obj_set_style_shadow_width(h_en_bar[i], 0, 0);
        lv_obj_set_style_pad_all(h_en_bar[i], 0, 0);
        lv_obj_remove_flag(h_en_bar[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(h_en_bar[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(h_en_bar[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(h_en_bar[i], px, pbot - 1);
        lv_obj_set_size(h_en_bar[i], 9, 1);
    }
    static const char * xlabels[5] = {"00:00", "06:00", "12:00", "18:00", "24:00"};
    for(int i = 0; i < 5; i++) {
        h_en_x_lbl[i] = mk_label(h_card_energy, f_state, COL_GRAY_TEXT, xlabels[i]);
        lv_obj_set_width(h_en_x_lbl[i], 58);
        lv_obj_set_style_text_align(h_en_x_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        int cx = px + (int)((float)pw * (float)i / 4.0f);
        lv_obj_set_pos(h_en_x_lbl[i], cx - 29, 210);
    }
    ui_update_house_energy();

    /* ===== INVERTER ===== */
    inverter_overlay = make_overlay(scr, "Інвертор", &inverter_back_btn_lbl, &lbl_inverter_title);

    ov_card_inv_status = ov_card(inverter_overlay, 8, 60, 464, 148);
    lv_obj_t * s1 = mk_label(ov_card_inv_status, f_label, COL_WHITE, "Режим:");
    lv_obj_set_pos(s1, 8, 4);
    lbl_inv_site_mode = mk_label(ov_card_inv_status, f_small_bold, COL_WHITE, "--");
    lv_obj_set_pos(lbl_inv_site_mode, 124, 4);
    lv_obj_set_width(lbl_inv_site_mode, 320);
    lv_obj_t * s2 = mk_label(ov_card_inv_status, f_label, COL_WHITE, "Статус:");
    lv_obj_set_pos(s2, 8, 48);
    lbl_inv_power_flow = mk_label(ov_card_inv_status, f_small_bold, COL_WHITE, "--");
    lv_obj_set_pos(lbl_inv_power_flow, 8, 90);
    lv_obj_set_width(lbl_inv_power_flow, 448);

    ov_card_inv_warn = ov_card(inverter_overlay, 8, 224, 464, 100);
    lbl_inv_warning_icon = mk_label(ov_card_inv_warn, f_icons_large, COL_GREEN, "\uE5CA");
    lv_obj_set_pos(lbl_inv_warning_icon, 4, 16);
    lv_obj_set_width(lbl_inv_warning_icon, 80);
    lv_obj_set_style_text_align(lbl_inv_warning_icon, LV_TEXT_ALIGN_CENTER, 0);
    lbl_inv_alarm_context = mk_label(ov_card_inv_warn, f_small_bold, COL_WHITE, "Немає проблем");
    lv_obj_set_pos(lbl_inv_alarm_context, 88, 8);
    lv_obj_set_width(lbl_inv_alarm_context, 360);
    lbl_inv_warning_details = mk_label(ov_card_inv_warn, f_small_mode, COL_WHITE, "Все працює стабільно");
    lv_obj_set_pos(lbl_inv_warning_details, 88, 52);
    lv_obj_set_width(lbl_inv_warning_details, 360);

    ov_card_inv_pv = ov_card(inverter_overlay, 8, 340, 464, 110);
    lv_obj_t * pv1_lbl = mk_label(ov_card_inv_pv, f_small, COL_WHITE, "PV1:");
    lv_obj_set_pos(pv1_lbl, 12, 8);
    lbl_inv_pv1_power = mk_label(ov_card_inv_pv, f_small_bold, COL_WHITE, "-- Вт");
    lv_obj_set_pos(lbl_inv_pv1_power, 72, 8);
    lv_obj_set_width(lbl_inv_pv1_power, 160);
    lv_obj_t * pv2_lbl = mk_label(ov_card_inv_pv, f_small, COL_WHITE, "PV2:");
    lv_obj_set_pos(pv2_lbl, 236, 8);
    lbl_inv_pv2_power = mk_label(ov_card_inv_pv, f_small_bold, COL_WHITE, "-- Вт");
    lv_obj_set_pos(lbl_inv_pv2_power, 296, 8);
    lv_obj_set_width(lbl_inv_pv2_power, 160);
    lbl_inv_pv1_voltage = mk_label(ov_card_inv_pv, f_small_bold, COL_WHITE, "-- В");
    lv_obj_set_pos(lbl_inv_pv1_voltage, 12, 58);
    lv_obj_set_width(lbl_inv_pv1_voltage, 220);
    lbl_inv_pv2_voltage = mk_label(ov_card_inv_pv, f_small_bold, COL_WHITE, "-- В");
    lv_obj_set_pos(lbl_inv_pv2_voltage, 236, 58);
    lv_obj_set_width(lbl_inv_pv2_voltage, 220);

    ov_card_inv_gen = ov_card(inverter_overlay, 8, 466, 464, 110);
    lv_obj_t * g1 = mk_label(ov_card_inv_gen, f_small, COL_WHITE, "Всього за день:");
    lv_obj_set_pos(g1, 12, 8);
    lbl_inv_pv_gen_day = mk_label(ov_card_inv_gen, f_small_bold, COL_WHITE, "-- кВт·год");
    lv_obj_set_pos(lbl_inv_pv_gen_day, 240, 8);
    lv_obj_set_width(lbl_inv_pv_gen_day, 200);
    lv_obj_t * g2 = mk_label(ov_card_inv_gen, f_small, COL_WHITE, "PV1:");
    lv_obj_set_pos(g2, 12, 58);
    lbl_inv_pv1_gen_day = mk_label(ov_card_inv_gen, f_small_bold, COL_WHITE, "-- кВт");
    lv_obj_set_pos(lbl_inv_pv1_gen_day, 80, 58);
    lv_obj_set_width(lbl_inv_pv1_gen_day, 160);
    lv_obj_t * g3 = mk_label(ov_card_inv_gen, f_small, COL_WHITE, "PV2:");
    lv_obj_set_pos(g3, 240, 58);
    lbl_inv_pv2_gen_day = mk_label(ov_card_inv_gen, f_small_bold, COL_WHITE, "-- кВт");
    lv_obj_set_pos(lbl_inv_pv2_gen_day, 308, 58);
    lv_obj_set_width(lbl_inv_pv2_gen_day, 150);

    /* priority window */
    ov_card_inv_priority = ov_card(inverter_overlay, 8, 592, 464, 132);
    lbl_inv_out_icon = mk_label(ov_card_inv_priority, f_mdi, COL_WHITE, "\U000F0D3E");
    lv_obj_set_pos(lbl_inv_out_icon, 12, 16);
    lv_obj_set_width(lbl_inv_out_icon, 34);
    lv_obj_set_style_text_align(lbl_inv_out_icon, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t * pl1 = mk_label(ov_card_inv_priority, f_small, COL_WHITE, "Пріоритет роботи:");
    lv_obj_set_pos(pl1, 58, 8);
    lbl_inv_out_val = mk_label(ov_card_inv_priority, f_small_bold, COL_WHITE, "--");
    lv_obj_set_pos(lbl_inv_out_val, 58, 38);
    lv_obj_set_width(lbl_inv_out_val, 390);
    lbl_inv_chg_icon = mk_label(ov_card_inv_priority, f_mdi, COL_WHITE, "\U000F05F1");
    lv_obj_set_pos(lbl_inv_chg_icon, 12, 76);
    lv_obj_set_width(lbl_inv_chg_icon, 34);
    lv_obj_set_style_text_align(lbl_inv_chg_icon, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t * pl2 = mk_label(ov_card_inv_priority, f_small, COL_WHITE, "Пріоритет зарядки:");
    lv_obj_set_pos(pl2, 58, 68);
    lbl_inv_chg_val = mk_label(ov_card_inv_priority, f_small_bold, COL_WHITE, "--");
    lv_obj_set_pos(lbl_inv_chg_val, 58, 98);
    lv_obj_set_width(lbl_inv_chg_val, 390);

    /* three temperatures, outer container has no background or frame */
    ov_card_inv_temps = ov_plain(inverter_overlay, 8, 740, 464, 96);
    static const char * temp_names[3] = {"Інвертор:", "PV:", "DC-DC:"};
    lv_obj_t * temp_vals[3] = {NULL, NULL, NULL};
    for(int i = 0; i < 3; i++) {
        lv_obj_t * tile = ov_card(ov_card_inv_temps, 4 + i * 154, 6, 146, 84);
        lv_obj_set_style_radius(tile, 14, 0);
        lv_obj_t * tn = mk_label(tile, f_state, COL_WHITE, temp_names[i]);
        lv_obj_set_pos(tn, 8, 6);
        lv_obj_set_width(tn, 130);
        temp_vals[i] = mk_label(tile, f_small_bold, COL_WHITE, "-- °C");
        lv_obj_set_pos(temp_vals[i], 8, 30);
        lv_obj_set_width(temp_vals[i], 130);
    }
    lbl_inv_temp_inv = temp_vals[0];
    lbl_inv_temp_pv = temp_vals[1];
    lbl_inv_temp_dcdc = temp_vals[2];

    /* ===== WIFI ===== */
    wifi_overlay = make_overlay(scr, "Wi-Fi", &wifi_back_btn_lbl, &lbl_wifi_title);

    lv_obj_t * cw1 = ov_card(wifi_overlay, 8, 108, 464, 140);
    lbl_wifi_ssid = mk_label(cw1, f_value, COL_WHITE, "—");
    lv_obj_set_pos(lbl_wifi_ssid, 16, 14);
    lbl_wifi_state = mk_label(cw1, f_small, COL_GRAY_TEXT, "…");
    lv_obj_set_pos(lbl_wifi_state, 16, 76);

    lv_obj_t * cw2 = ov_card(wifi_overlay, 8, 264, 464, 320);
    lbl_wifi_ip = mk_label(cw2, f_small, COL_WHITE, "IP: —");
    lv_obj_set_pos(lbl_wifi_ip, 12, 16);
    lbl_wifi_gw = mk_label(cw2, f_small, COL_WHITE, "Шлюз: —");
    lv_obj_set_pos(lbl_wifi_gw, 12, 80);
    lbl_wifi_sig = mk_label(cw2, f_small, COL_WHITE, "Сигнал: —");
    lv_obj_set_pos(lbl_wifi_sig, 12, 144);
    lbl_wifi_link = mk_label(cw2, f_small, COL_WHITE, "З'єднання: —");
    lv_obj_set_pos(lbl_wifi_link, 12, 208);
    lbl_wifi_mac = mk_label(cw2, f_small, COL_WHITE, "MAC: —");
    lv_obj_set_pos(lbl_wifi_mac, 12, 272);

    lv_obj_t * cw3 = ov_card(wifi_overlay, 8, 600, 464, 132);
    lv_obj_t * wh1 = mk_label(cw3, f_small, COL_GRAY_TEXT, "Змінити мережу / пароль:");
    lv_obj_set_pos(wh1, 12, 14);
    lv_obj_t * wh2 = mk_label(cw3, f_small, COL_WHITE, "http://192.168.5.140:8080");
    lv_obj_set_pos(wh2, 12, 78);

    /* ===== СВІТЛО: 21 світило + датчики кухні ===== */
    light_overlay = make_overlay(scr, "Світло", &lightov_back_btn_lbl, &lbl_lightov_title);
    lp_temp = lp_hum = NAN;
    lp_last_toggle_ms = 0;
    lp_sensor_temp_lbl = lp_sensor_hum_lbl = NULL;
    for(int i = 0; i < LP_N_LIGHTS; i++) {
        lp_on[i] = -1;
        lp_pct[i] = 0;
        lp_pend_on[i] = -1;
        lp_pend_pct[i] = -1;
        lp_pend_until[i] = 0;
        lp_card[i] = NULL;
        lp_icon[i] = NULL;
        lp_name_lbl[i] = NULL;
        lp_status[i] = NULL;
        lp_sw[i] = NULL;
        lp_pct_lbl[i] = NULL;
        lp_slider[i] = NULL;
    }
    /* the list of rooms is taller than the page, so it lives in a vertical scroller */
    lp_scroll = lv_obj_create(light_overlay);
    lv_obj_set_pos(lp_scroll, 0, 52);
    lv_obj_set_size(lp_scroll, 480, 802);
    lv_obj_set_style_bg_opa(lp_scroll, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(lp_scroll, 0, 0);
    lv_obj_set_style_pad_all(lp_scroll, 0, 0);
    lv_obj_set_style_radius(lp_scroll, 0, 0);
    lv_obj_add_flag(lp_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(lp_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(lp_scroll, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(lp_scroll, lp_scroll_event_cb, LV_EVENT_ALL, NULL);

    lv_obj_t * corridor_head = mk_label(lp_scroll, f_state, COL_WHITE, "Коридор");
    lv_obj_set_pos(corridor_head, 16, 10);
    lp_dim_card(lp_scroll, 8, 44, 464, 112, 0);                 /* corridor */
    lp_switch_card(lp_scroll, 8, 164, 228, 86, 1, false);       /* corridor_foot_light */
    lp_switch_card(lp_scroll, 244, 164, 228, 86, 2, false);     /* outdoor */
    lp_switch_card(lp_scroll, 8, 258, 464, 82, 3, true);        /* garage */
    lp_switch_card(lp_scroll, 8, 348, 228, 86, 4, false);       /* saray_1 */
    lp_switch_card(lp_scroll, 244, 348, 228, 86, 5, false);     /* saray_2 */
    lv_obj_t * khead = mk_label(lp_scroll, f_state, COL_WHITE, "Кухня");
    lv_obj_set_pos(khead, 16, 440);
    lp_dim_card(lp_scroll, 8, 466, 464, 104, 6);                /* kukhnia_osnovne */
    lp_dim_card(lp_scroll, 8, 578, 464, 104, 7);                /* kitchen_cell_group */
    lp_switch_card(lp_scroll, 8, 690, 228, 84, 8, false);       /* kitchen_work_zone_light */
    lp_sensor_card(lp_scroll, 244, 690, 228, 84);               /* temp + humidity */

    lv_obj_t * lhead = mk_label(lp_scroll, f_state, COL_WHITE, "Вітальня");
    lv_obj_set_pos(lhead, 16, 790);
    lp_switch_card(lp_scroll, 8, 816, 228, 86, 9, false);       /* main_light_switch */
    lp_switch_card(lp_scroll, 244, 816, 228, 86, 10, false);    /* garderobna */

    lv_obj_t * bhead = mk_label(lp_scroll, f_state, COL_WHITE, "Спальня");
    lv_obj_set_pos(bhead, 16, 928);
    lp_switch_card(lp_scroll, 8, 954, 464, 82, 11, true);       /* bedroom_top_light */
    lp_switch_card(lp_scroll, 8, 1048, 228, 86, 12, false);     /* bedroom_table_lamp */
    lp_switch_card(lp_scroll, 244, 1048, 228, 86, 13, false);   /* light_under_bed */
    lp_switch_card(lp_scroll, 8, 1146, 228, 86, 14, false);     /* sonoff_1000e185eb */
    lp_switch_card(lp_scroll, 244, 1146, 228, 86, 15, false);   /* sonoff_1000e16600 */

    lv_obj_t * ohead = mk_label(lp_scroll, f_state, COL_WHITE, "Кабінет та серверна");
    lv_obj_set_pos(ohead, 16, 1256);
    lp_dim_card(lp_scroll, 8, 1282, 464, 104, 16);              /* office_light */
    lp_switch_card(lp_scroll, 8, 1394, 228, 86, 17, false);     /* serverna_top_light */
    lp_switch_card(lp_scroll, 244, 1394, 228, 86, 18, false);   /* serverna_led */

    lv_obj_t * bathhead = mk_label(lp_scroll, f_state, COL_WHITE, "Ванна");
    lv_obj_set_pos(bathhead, 16, 1504);
    lp_switch_card(lp_scroll, 8, 1530, 228, 86, 19, false);     /* bathroom_main_light */
    lp_switch_card(lp_scroll, 244, 1530, 228, 86, 20, false);   /* bathroom_mirror_lights */

    /* ===== ДІМ: home dashboard + lights list ===== */
    build_house_pages(scr);

    /* ===== main-screen hooks ===== */    lv_obj_add_event_cb(battery_card, battery_card_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(pill_home, pill_home_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(pill_pv, pill_pv_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(pill_batt, pill_batt_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(btn_light, btn_light_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(btn_home, btn_home_cb, LV_EVENT_CLICKED, NULL);

    close_battery_timer = lv_timer_create(close_timer_cb, 30000, battery_overlay);
    lv_timer_pause(close_battery_timer);
    close_home_timer = lv_timer_create(close_timer_cb, 30000, home_power_overlay);
    lv_timer_pause(close_home_timer);
    close_inverter_timer = lv_timer_create(close_timer_cb, 30000, inverter_overlay);
    lv_timer_pause(close_inverter_timer);
    close_wifi_timer = lv_timer_create(close_timer_cb, 30000, wifi_overlay);
    lv_timer_pause(close_wifi_timer);
    close_light_timer = lv_timer_create(close_timer_cb, 30000, light_overlay);
    lv_timer_pause(close_light_timer);
    close_house_timer = lv_timer_create(close_timer_cb, 60000, house_overlay);
    lv_timer_pause(close_house_timer);
    close_home_lights_timer = lv_timer_create(close_timer_cb, 30000, home_lights_overlay);
    lv_timer_pause(close_home_lights_timer);
}

static int hw_mic_fd = -1;
static int hw_mic_prev = -1;

/* physical mute switch: gpio-keys event1, SW_MUTE_DEVICE (bit 14 of EVIOCGSW) */
static int hw_mic_read(int * out)
{
    if(hw_mic_fd < 0) hw_mic_fd = open("/dev/input/event1", O_RDONLY | O_NONBLOCK);
    if(hw_mic_fd < 0) return -1;
    unsigned long sw = 0;
    if(ioctl(hw_mic_fd, EVIOCGSW(sizeof(sw)), &sw) < 0) return -1;
    *out = (sw & (1UL << SW_MUTE_DEVICE)) ? 1 : 0;
    return 0;
}
static int hw_mic_muted(void)
{
    int m = 0;
    return hw_mic_read(&m) == 0 ? m : 0;
}
static void hw_mic_init(void)
{
    int m = 0;
    if(hw_mic_read(&m) == 0) hw_mic_prev = m;
}

static void mic_icon_update(void)
{
    int hw_muted = hw_mic_muted();
    int mic_on = (settings[S_MIC_ON].val && !hw_muted) ? 1 : 0;
    int assist_on = settings[S_ASSIST_ON].val ? 1 : 0;
    int mode = !mic_on ? 0 : (assist_on ? 1 : 2);
    if(mode == mic_icon_mode && lbl_mic_icon) return;
    mic_icon_mode = mode;
    const char * glyph = (mode == 0) ? "\uE02B" : "\uE029";
    uint32_t color = (mode == 0) ? COL_RED : (mode == 1 ? COL_BLUE : COL_GRAY_TEXT);
    if(lbl_mic_icon) {
        lv_label_set_text(lbl_mic_icon, glyph);
        lv_obj_set_style_text_color(lbl_mic_icon, lv_color_hex(color), 0);
    }
    if(ss_mic_icon) {
        lv_label_set_text(ss_mic_icon, glyph);
        lv_obj_set_style_text_color(ss_mic_icon, lv_color_hex(color), 0);
    }
}

static void mic_wav_u16(FILE * f, unsigned v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }
static void mic_wav_u32(FILE * f, unsigned v) { mic_wav_u16(f, v & 0xffff); mic_wav_u16(f, (v >> 16) & 0xffff); }

/* short two-tone feedback when the mic is muted/unmuted (ascending = on, descending = off) */
static void mic_toggle_sound(int on)
{
    int vol = settings[S_VOLUME].val;
    if(vol <= 0) return;
    if(vol > 100) vol = 100;
    const int rate = 16000, n1 = rate * 90 / 1000, gap = rate * 35 / 1000;
    int nsamp = n1 * 2 + gap;
    unsigned total = (unsigned)nsamp * 2u;
    FILE * f = fopen("/tmp/tpp05_mic.wav", "wb");
    if(!f) return;
    fwrite("RIFF", 1, 4, f); mic_wav_u32(f, 36u + total); fwrite("WAVEfmt ", 1, 8, f);
    mic_wav_u32(f, 16); mic_wav_u16(f, 1); mic_wav_u16(f, 1);
    mic_wav_u32(f, (unsigned)rate); mic_wav_u32(f, (unsigned)rate * 2u);
    mic_wav_u16(f, 2); mic_wav_u16(f, 16); fwrite("data", 1, 4, f); mic_wav_u32(f, total);
    const double pi2 = 6.283185307179586;
    double f1 = on ? 740.0 : 880.0, f2 = on ? 988.0 : 554.0;
    double amp = 9000.0 * (double)vol / 100.0;
    for(int i = 0; i < nsamp; i++) {
        double s = 0.0;
        if(i < n1) {
            double env = (double)i / (double)n1;
            s = sin(pi2 * f1 * (double)i / (double)rate) * env;
        } else if(i >= n1 + gap) {
            int j = i - n1 - gap;
            double env = 1.0 - (double)j / (double)n1;
            if(env < 0.0) env = 0.0;
            s = sin(pi2 * f2 * (double)j / (double)rate) * env;
        }
        int16_t v = (int16_t)lround(s * amp);
        fputc(v & 255, f); fputc((v >> 8) & 255, f);
    }
    fclose(f);
    int rc = system("aplay -q /tmp/tpp05_mic.wav >/dev/null 2>&1 &");
    (void)rc;
}

static void mic_btn_cb(lv_event_t * e)
{
    (void)e;
    int on = settings[S_MIC_ON].val ? 0 : 1;
    settings[S_MIC_ON].val = on;
    settings_save_now();
    mic_icon_update();
    mic_toggle_sound(on);
    fprintf(stderr, "mic button: mic_on=%d\n", on);
}

/* ---- build UI ---- */
static void build_ui(void)
{
    lv_obj_t * scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BLACK), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* theme toggle — in the header row, before the clock */
    theme_btn = lv_obj_create(scr);
    lv_obj_set_pos(theme_btn, 6, 2);
    lv_obj_set_size(theme_btn, 56, 56);
    lv_obj_set_style_bg_opa(theme_btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(theme_btn, 0, 0);
    lv_obj_set_style_shadow_width(theme_btn, 0, 0);
    lv_obj_set_style_pad_all(theme_btn, 0, 0);
    lv_obj_remove_flag(theme_btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(theme_btn, LV_OBJ_FLAG_CLICKABLE);
    theme_btn_lbl = mk_label(theme_btn, f_icons, COL_WHITE, "\uE51C");
    lv_obj_center(theme_btn_lbl);
    lv_obj_add_event_cb(theme_btn, theme_btn_cb, LV_EVENT_CLICKED, NULL);

    title_label = mk_label(scr, f_title, COL_WHITE, "--:--");   /* live clock (Kyiv), replaces the title */
    lv_obj_align(title_label, LV_ALIGN_TOP_LEFT, 72, 10);

    /* header right: only wifi now (inverter mode moved into the PV pill) */
    lbl_wifi_icon = mk_label(scr, f_icons, COL_GRAY_TEXT, "\uE648");
    lv_obj_align(lbl_wifi_icon, LV_ALIGN_TOP_RIGHT, -16, 8);
    lbl_mic_icon = mk_label(scr, f_icons, COL_GRAY_TEXT, "\uE029");
    lv_obj_align(lbl_mic_icon, LV_ALIGN_TOP_RIGHT, -68, 8);
    lv_obj_add_flag(lbl_mic_icon, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(lbl_mic_icon, 14);
    lv_obj_add_event_cb(lbl_mic_icon, mic_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(lbl_wifi_icon, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(lbl_wifi_icon, 14);
    lv_obj_add_event_cb(lbl_wifi_icon, wifi_icon_cb, LV_EVENT_CLICKED, NULL);

    /* battery card */
    battery_card = lv_obj_create(scr);
    lv_obj_set_pos(battery_card, 16, 60);
    lv_obj_set_size(battery_card, 448, 224);
    style_card(battery_card, 20);
    lv_obj_set_style_bg_opa(battery_card, LV_OPA_50, 0);

    batt_dir_icon = mk_label(battery_card, f_batt_dir, COL_BLACK, "");
    lv_obj_set_pos(batt_dir_icon, 16, 12);

    pct_label = mk_label(battery_card, f_pct, COL_BLACK, "--%");
    lv_obj_set_pos(pct_label, 84, 12);

    batt_voltage_lbl = mk_label(battery_card, f_value, COL_GRAY_TEXT, "-- В");
    lv_obj_align(batt_voltage_lbl, LV_ALIGN_TOP_RIGHT, -24, 24);

    batt_power_lbl = mk_label(battery_card, f_small, COL_GRAY_TEXT, "-- Вт");
    lv_obj_align(batt_power_lbl, LV_ALIGN_TOP_RIGHT, -24, 64);

    battery_bar = lv_bar_create(battery_card);
    lv_obj_set_pos(battery_bar, 20, 116);
    lv_obj_set_size(battery_bar, 408, 40);
    lv_bar_set_range(battery_bar, 0, 100);
    lv_bar_set_value(battery_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_radius(battery_bar, 8, LV_PART_MAIN);
    lv_obj_set_style_bg_color(battery_bar, lv_color_hex(COL_WHITE), LV_PART_MAIN);
    lv_obj_set_style_border_width(battery_bar, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(battery_bar, lv_color_hex(COL_BLACK), LV_PART_MAIN);
    lv_obj_set_style_radius(battery_bar, 6, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(battery_bar, lv_color_hex(COL_GREEN), LV_PART_INDICATOR);

    time_info_label = mk_label(battery_card, f_small, COL_GREEN, "Батарея в очікуванні");
    lv_obj_set_pos(time_info_label, 20, 164);
    lv_obj_set_width(time_info_label, 408);

    /* pills */
    struct {
        int x;
        const char *icon;
        uint32_t col;
        const char *val;
        lv_obj_t **pill, **arc, **icon_lbl, **value;
    } P[3] = {
        { 8,   "\uE88A", COL_GREEN,  "-- Вт",  &pill_home, &home_arc, &home_icon_lbl, &home_value },
        { 164, "\uEC0F", COL_ORANGE, "-- Вт",  &pill_pv,   &pv_arc,   &pv_icon_lbl,   &pv_value   },
        { 320, "\uF255", COL_GREEN,  "-- А/г", &pill_batt, &batt_arc, &batt_icon_lbl, &batt_val_card },
    };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *pill = lv_obj_create(scr);
        lv_obj_set_pos(pill, P[i].x, 288);
        lv_obj_set_size(pill, 152, 128);
        style_card(pill, 24);
        lv_obj_set_style_bg_opa(pill, LV_OPA_50, 0);

        lv_obj_t *arc = lv_arc_create(pill);
        lv_obj_set_pos(arc, 42, 8);
        lv_obj_set_size(arc, 68, 68);
        lv_arc_set_bg_angles(arc, 135, 45);
        lv_arc_set_angles(arc, 135, 45);
        lv_arc_set_range(arc, 0, 100);
        lv_arc_set_value(arc, 0);
        lv_obj_set_style_arc_width(arc, 6, LV_PART_MAIN);
        lv_obj_set_style_arc_width(arc, 6, LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(arc, lv_color_hex(P[i].col), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
        lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *icon = mk_label(pill, f_icons, P[i].col, P[i].icon);
        lv_obj_align_to(icon, arc, LV_ALIGN_CENTER, 0, 0);

        lv_obj_t *val = mk_label(pill, f_value, COL_BLACK, P[i].val);
        lv_obj_set_width(val, 152);
        lv_obj_set_style_text_align(val, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(val, 0, 76);

        *P[i].pill = pill; *P[i].arc = arc; *P[i].icon_lbl = icon; *P[i].value = val;
    }

    /* inverter mode (SBU/SUB): inside the PV pill, centered under the generation value, small font */
    status_label = mk_label(pill_pv, f_state, COL_GRAY_TEXT, "--");
    lv_obj_set_width(status_label, 152);
    lv_obj_set_style_text_align(status_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(status_label, 0, 107);

    /* consumption (sensor.vkhid_gr2pw_power) under home kW, same placement as SBU/SUB */
    lbl_home_cons = mk_label(pill_home, f_state, COL_BLACK, "-- Вт");
    lv_obj_set_width(lbl_home_cons, 152);
    lv_obj_set_style_text_align(lbl_home_cons, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(lbl_home_cons, 0, 107);

    /* grid outage icon: top-right corner of the home pill, shown only when grid is off */
    lbl_home_grid_icon = mk_label(pill_home, f_grid_off, COL_RED, have_grid_tower_icon ? "\U000F19DD" : "\uE3EB");
    lv_obj_align(lbl_home_grid_icon, LV_ALIGN_TOP_RIGHT, -12, 12);
    lv_obj_add_flag(lbl_home_grid_icon, LV_OBJ_FLAG_HIDDEN);

    /* warning icon: top-right corner of the PV (middle) pill */
    lbl_main_warning_icon = mk_label(pill_pv, f_icons_small, COL_GREEN, "\uE5CA");
    lv_obj_align(lbl_main_warning_icon, LV_ALIGN_TOP_RIGHT, -12, 12);

    /* graph */
    graph_title = mk_label(scr, f_label, COL_WHITE, "Генерація PV");
    lv_obj_set_pos(graph_title, 16, 424);
    lv_obj_set_width(graph_title, 448);
    lv_obj_set_style_text_align(graph_title, LV_TEXT_ALIGN_CENTER, 0);

    pv_day_lbl = mk_label(scr, f_small_mode, COL_WHITE, "Сьогодні: -- кВт·г");
    lv_obj_set_pos(pv_day_lbl, 16, 462);

    pv_rem_lbl = mk_label(scr, f_small_mode, COL_WHITE, "Залишок: -- кВт·г");
    lv_obj_align(pv_rem_lbl, LV_ALIGN_TOP_RIGHT, -16, 462);

    y_scale_max = mk_label(scr, f_small_mode, COL_WHITE, "3.0");
    lv_obj_set_pos(y_scale_max, 8, 494);
    lv_obj_set_width(y_scale_max, 56);
    lv_obj_set_style_text_align(y_scale_max, LV_TEXT_ALIGN_RIGHT, 0);

    y_scale_mid = mk_label(scr, f_small_mode, COL_WHITE, "1.5");
    lv_obj_set_pos(y_scale_mid, 8, 592);
    lv_obj_set_width(y_scale_mid, 56);
    lv_obj_set_style_text_align(y_scale_mid, LV_TEXT_ALIGN_RIGHT, 0);

    y_scale_zero = mk_label(scr, f_small_mode, COL_WHITE, "0.0");
    lv_obj_set_pos(y_scale_zero, 8, 692);
    lv_obj_set_width(y_scale_zero, 56);
    lv_obj_set_style_text_align(y_scale_zero, LV_TEXT_ALIGN_RIGHT, 0);

    pv_canvas = lv_canvas_create(scr);
    lv_obj_set_pos(pv_canvas, 80, 492);
    lv_canvas_set_buffer(pv_canvas, canvas_buf, CANVAS_W, CANVAS_H, LV_COLOR_FORMAT_ARGB8888);

    /* action buttons under the graph: Світло / Дім (same translucent pill style as the top cards) */
    btn_light = lv_obj_create(scr);
    lv_obj_set_pos(btn_light, 16, 730);
    lv_obj_set_size(btn_light, 208, 108);
    lv_obj_set_style_radius(btn_light, 24, 0);
    lv_obj_set_style_border_width(btn_light, 0, 0);
    lv_obj_set_style_shadow_width(btn_light, 0, 0);
    lv_obj_set_style_bg_color(btn_light, lv_color_hex(COL_PILL_BG_D), 0);
    lv_obj_set_style_bg_opa(btn_light, LV_OPA_50, 0);
    lv_obj_set_style_pad_all(btn_light, 0, 0);
    lv_obj_remove_flag(btn_light, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(btn_light, LV_OBJ_FLAG_CLICKABLE);
    btn_light_icon = mk_label(btn_light, f_icons_large, COL_ORANGE, "\uE0F0");
    lv_obj_align(btn_light_icon, LV_ALIGN_TOP_MID, 0, 10);
    btn_light_lbl = mk_label(btn_light, f_label, COL_WHITE, "Світло");
    lv_obj_align(btn_light_lbl, LV_ALIGN_TOP_MID, 0, 62);
    /* enabled lights counter: round outlined badge, top-right of the button */
    lv_obj_t * lbadge = lv_obj_create(btn_light);
    light_badge = lbadge;
    lv_obj_set_size(lbadge, 34, 34);
    lv_obj_align(lbadge, LV_ALIGN_TOP_RIGHT, -8, 8);
    lv_obj_set_style_radius(lbadge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(lbadge, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(lbadge, 2, 0);
    lv_obj_set_style_border_color(lbadge, lv_color_hex(COL_ORANGE), 0);
    lv_obj_set_style_border_opa(lbadge, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(lbadge, 0, 0);
    lv_obj_set_style_pad_all(lbadge, 0, 0);
    lv_obj_remove_flag(lbadge, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(lbadge, LV_OBJ_FLAG_CLICKABLE);
    lbl_light_badge_lbl = mk_label(lbadge, f_state, COL_ORANGE, "0");
    lv_obj_center(lbl_light_badge_lbl);

    btn_home = lv_obj_create(scr);
    lv_obj_set_pos(btn_home, 256, 730);
    lv_obj_set_size(btn_home, 208, 108);
    lv_obj_set_style_radius(btn_home, 24, 0);
    lv_obj_set_style_border_width(btn_home, 0, 0);
    lv_obj_set_style_shadow_width(btn_home, 0, 0);
    lv_obj_set_style_bg_color(btn_home, lv_color_hex(COL_PILL_BG_D), 0);
    lv_obj_set_style_bg_opa(btn_home, LV_OPA_50, 0);
    lv_obj_set_style_pad_all(btn_home, 0, 0);
    lv_obj_remove_flag(btn_home, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(btn_home, LV_OBJ_FLAG_CLICKABLE);
    btn_home_icon = mk_label(btn_home, f_icons_large, COL_GREEN, "\uE88A");
    lv_obj_align(btn_home_icon, LV_ALIGN_TOP_MID, 0, 10);
    btn_home_lbl = mk_label(btn_home, f_label, COL_WHITE, "Дім");
    lv_obj_align(btn_home_lbl, LV_ALIGN_TOP_MID, 0, 62);


    build_overlays(scr);

    /* screensaver overlay (top layer): dimmed background image + big centred clock */
    ss_ov = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(ss_ov);
    lv_obj_set_pos(ss_ov, 0, 0);
    lv_obj_set_size(ss_ov, UI_W, UI_H);
    lv_obj_set_style_bg_color(ss_ov, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(ss_ov, LV_OPA_COVER, 0);
    if(bg_loaded) {
        lv_obj_set_style_bg_image_src(ss_ov, &bg_dsc, 0);
        lv_obj_set_style_bg_image_opa(ss_ov, 150, 0);   /* dimmed background */
    }
    lv_obj_remove_flag(ss_ov, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(ss_ov, LV_OBJ_FLAG_CLICKABLE);
    ss_clock = lv_label_create(ss_ov);
    lv_obj_set_style_text_font(ss_clock, f_ss_clock, 0);
    lv_obj_set_style_text_color(ss_clock, lv_color_hex(COL_WHITE), 0);
    lv_label_set_text(ss_clock, "--:--");
    lv_obj_align(ss_clock, LV_ALIGN_CENTER, 0, -44);
    ss_date = lv_label_create(ss_ov);
    lv_obj_set_style_text_font(ss_date, f_ss_date, 0);
    lv_obj_set_style_text_color(ss_date, lv_color_hex(0xD8E6F0), 0);
    lv_obj_set_style_text_align(ss_date, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(ss_date, 464);
    lv_label_set_long_mode(ss_date, LV_LABEL_LONG_DOT);
    lv_label_set_text(ss_date, "");
    lv_obj_align(ss_date, LV_ALIGN_CENTER, 0, 56);
    ss_mic_icon = lv_label_create(ss_ov);
    lv_obj_set_style_text_font(ss_mic_icon, f_icons, 0);
    lv_obj_set_style_text_color(ss_mic_icon, lv_color_hex(COL_GRAY_TEXT), 0);
    lv_label_set_text(ss_mic_icon, "\uE029");
    lv_obj_align(ss_mic_icon, LV_ALIGN_TOP_RIGHT, -22, 10);

    /* weather at the bottom of the screensaver: icon + temperature on the first line,
       condition on the second line, both centred */
    ss_weather_row = lv_obj_create(ss_ov);
    lv_obj_remove_style_all(ss_weather_row);
    lv_obj_set_size(ss_weather_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(ss_weather_row, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ss_weather_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(ss_weather_row, 4, 0);
    lv_obj_align(ss_weather_row, LV_ALIGN_BOTTOM_MID, 0, -47);
    lv_obj_remove_flag(ss_weather_row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(ss_weather_row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t * ss_weather_top = lv_obj_create(ss_weather_row);
    lv_obj_remove_style_all(ss_weather_top);
    lv_obj_set_size(ss_weather_top, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(ss_weather_top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ss_weather_top, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ss_weather_top, 14, 0);
    lv_obj_remove_flag(ss_weather_top, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(ss_weather_top, LV_OBJ_FLAG_CLICKABLE);
    ss_weather_icon = lv_label_create(ss_weather_top);
    lv_obj_set_style_text_font(ss_weather_icon, f_icons_large, 0);
    lv_obj_set_style_text_color(ss_weather_icon, lv_color_hex(COL_WHITE), 0);
    lv_label_set_text(ss_weather_icon, "\uE2BD");
    ss_weather_temp = lv_label_create(ss_weather_top);
    lv_obj_set_style_text_font(ss_weather_temp, f_title, 0);
    lv_obj_set_style_text_color(ss_weather_temp, lv_color_hex(COL_WHITE), 0);
    lv_label_set_text(ss_weather_temp, "");
    ss_weather_cond = lv_label_create(ss_weather_row);
    lv_obj_set_style_text_font(ss_weather_cond, f_small, 0);
    lv_obj_set_style_text_color(ss_weather_cond, lv_color_hex(COL_GRAY_BORDER), 0);
    lv_obj_set_width(ss_weather_cond, 464);
    lv_obj_set_style_text_align(ss_weather_cond, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ss_weather_cond, LV_LABEL_LONG_DOT);
    lv_label_set_text(ss_weather_cond, "");
    lv_obj_add_flag(ss_weather_row, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_flag(ss_ov, LV_OBJ_FLAG_HIDDEN);
    build_assistant_overlay();
    mic_icon_update();
}

/* ================= sensors: light + presence + backlight ================= */
static int read_int_file(const char * path)
{
    FILE * f = fopen(path, "r");
    if(!f) return -1;
    int v = -1;
    if(fscanf(f, "%d", &v) != 1) v = -1;
    fclose(f);
    return v;
}

static void backlight_set(int v)
{
    if(v < 0) v = 0;
    if(v > backlight_max) v = backlight_max;
    FILE * f = fopen(BL_DIR "brightness", "w");
    if(!f) return;
    fprintf(f, "%d\n", v);
    fclose(f);
    backlight_now = v;
}

/* all brightness changes go through here: backlight_set() is only the hw write */
static void backlight_go(int v)
{
    if(v < 0) v = 0;
    if(v > backlight_max) v = backlight_max;
    if(backlight_now < 0) { backlight_set(v); bl_target = v; return; }
    bl_target = v;
}

/* 25 ms ramp timer: move ~16% of the remaining distance per tick (≈0.6-0.9 s full swing) */
static void bl_ramp_cb(lv_timer_t * t)
{
    (void)t;
    if(bl_target < 0 || backlight_now < 0 || backlight_now == bl_target) return;
    int diff = bl_target - backlight_now;
    int step = (int)((float)diff * 0.16f);
    if(step == 0) step = (diff > 0) ? 1 : -1;
    int nv = backlight_now + step;
    if((diff > 0 && nv > bl_target) || (diff < 0 && nv < bl_target)) nv = bl_target;
    backlight_set(nv);
}

static int auto_brightness_target(void)
{
    int bmin = settings[S_BRIGHT_MIN].val, bmax = settings[S_BRIGHT_MAX].val;
    if(bmax < bmin) bmax = bmin;
    if(lux_sm < 0) return bl_target >= 0 ? bl_target : (backlight_now >= 0 ? backlight_now : bmin);
    float full = (float)settings[S_LUX_BRIGHT_MAX].val / 100.0f;
    if(full < 0.01f) full = 0.01f;
    float denom = log10f(full + 1.0f);
    float f = denom > 0.0001f ? log10f(lux_sm + 1.0f) / denom : 1.0f;   /* lux_bright_max lx -> 1.0 */
    if(f < 0) f = 0;
    if(f > 1) f = 1;
    int v = bmin + (int)((bmax - bmin) * f + 0.5f);
    if(v < bmin) v = bmin;
    if(v > bmax) v = bmax;
    return v;
}

static int screensaver_target(void)
{
    int dim = settings[S_PRES_DIM].val;
    if(dim < 0) dim = 0;
    if(dim > 255) dim = 255;
    if(!settings[S_SS_LUX].val || lux_sm < 0) return dim;
    int bmin = settings[S_SS_BRIGHT_MIN].val;
    int bmax = settings[S_SS_BRIGHT_MAX].val;
    if(bmin < 0) bmin = 0;
    if(bmin > 255) bmin = 255;
    if(bmax < bmin) bmax = bmin;
    if(bmax > 255) bmax = 255;
    float lo = (float)settings[S_SS_LUX_MIN].val / 100.0f;
    float hi = (float)settings[S_SS_LUX_MAX].val / 100.0f;
    if(hi <= lo) hi = lo + 0.01f;
    float denom = log10f(hi + 1.0f) - log10f(lo + 1.0f);
    float f = denom > 0.0001f
        ? (log10f(lux_sm + 1.0f) - log10f(lo + 1.0f)) / denom
        : (lux_sm >= hi ? 1.0f : 0.0f);
    if(f < 0) f = 0;
    if(f > 1) f = 1;
    int v = bmin + (int)((float)(bmax - bmin) * f + 0.5f);
    if(v < bmin) v = bmin;
    if(v > bmax) v = bmax;
    return v;
}

static void ss_sync(void)
{
    if(!ss_ov) return;
    bool show = screen_sleeping && settings[S_SCREENSAVER].val && !overlay_visible(assist_ov);
    bool hidden = lv_obj_has_flag(ss_ov, LV_OBJ_FLAG_HIDDEN);
    if(show && hidden) { lv_obj_remove_flag(ss_ov, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(ss_ov); }
    else if(!show && !hidden) lv_obj_add_flag(ss_ov, LV_OBJ_FLAG_HIDDEN);
}

static void sensor_timer_cb(lv_timer_t * t)
{
    (void)t;
    /* requests from the web API (HA integration) — executed on the LVGL thread */
    if(web_theme_mode_dirty) {
        web_theme_mode_dirty = 0;
        if(theme_mode == 1) is_dark = false;
        else if(theme_mode == 2) is_dark = true;
        else last_auto_dark = -1;
        apply_theme();
        update_pv_chart();
        theme_write_state();
        if(theme_mode == 0) theme_check_time();
    }
    if(web_theme_toggle_req) {
        web_theme_toggle_req = 0;
        is_dark = !is_dark;
        apply_theme();
        update_pv_chart();
        if(theme_mode == 0) theme_write_state();
    }
    int wake_req = web_wake_req;
    if(wake_req) { web_wake_req = 0; last_activity = lv_tick_get(); }
    {
        int hw_m = hw_mic_muted();
        if(hw_mic_prev < 0) hw_mic_prev = hw_m;
        else if(hw_m != hw_mic_prev) {
            hw_mic_prev = hw_m;
            fprintf(stderr, "hw mic: %s\n", hw_m ? "muted" : "unmuted");
            mic_toggle_sound(!hw_m);
        }
    }
    mic_icon_update();
    /* wifi indicator (blue = connected, grey = not) */
    int wup = wifi_iface_up() ? 1 : 0;
    if(wup != wifi_up) {
        wifi_up = wup;
        lv_label_set_text(lbl_wifi_icon, wup ? "\uE63E" : "\uE648");
        lv_obj_set_style_text_color(lbl_wifi_icon, lv_color_hex(wup ? COL_BLUE : COL_GRAY_TEXT), 0);
    }
    /* light sensor (cg5256): raw * scale = lux */
    int raw = read_int_file(SENS_LIGHT_RAW);
    if(raw >= 0) {
        float lux = (float)raw * lux_scale;
        if(lux_sm < 0) lux_sm = lux;
        else lux_sm += (lux - lux_sm) * 0.35f;
    }
    /* ToF presence sensor (vi5300): distance in mm */
    int d = read_int_file(SENS_DIST_RAW);
    if(d >= 0) dist_mm = d;

    int pres = (dist_mm > 0 && dist_mm < settings[S_PRES_DIST].val) ? 1 : 0;
    presence_now = pres;

    /* activity: presence, touch, or an open overlay keeps the screen awake */
    uint32_t now = lv_tick_get();
    lv_indev_t * ind = lv_indev_get_next(NULL);
    int touch = (ind && lv_indev_get_state(ind) == LV_INDEV_STATE_PRESSED) ? 1 : 0;
    if(touch) last_activity = now;
    if(touch) {
        if(overlay_visible(house_overlay) && close_house_timer) lv_timer_reset(close_house_timer);
        if(overlay_visible(home_lights_overlay) && close_home_lights_timer) lv_timer_reset(close_home_lights_timer);
    }
    overlay_timers_refresh();
    if(overlay_visible(battery_overlay) || overlay_visible(home_power_overlay) || overlay_visible(inverter_overlay) || overlay_visible(wifi_overlay) || overlay_visible(light_overlay) || overlay_visible(house_overlay) || overlay_visible(home_lights_overlay) || overlay_visible(assist_ov)) last_activity = now;
    if(pres) last_activity = now;

    /* sleep state machine */
    int want_sleep = screen_sleeping;
    if(!settings[S_PRES_ON].val) {
        want_sleep = 0;
    } else if(!screen_sleeping) {
        uint32_t tmo_ms = (uint32_t)settings[S_PRES_TIMEOUT].val * 1000u;
        if(now - last_activity > tmo_ms) want_sleep = 1;
    } else if(pres || touch || wake_req) {
        want_sleep = 0;
    }
    if(want_sleep && !screen_sleeping) {
        pre_sleep_brightness = bl_target >= 0 ? bl_target : (backlight_now >= 0 ? backlight_now : settings[S_BRIGHT_MAX].val);
        /* screensaver needs to stay visible: always dim, never turn the panel fully off */
        if(settings[S_SCREENSAVER].val) backlight_go(screensaver_target());
        else backlight_go(settings[S_PRES_ACTION].val == 1 ? 0 : settings[S_PRES_DIM].val);   /* fade out */
        screen_sleeping = 1;
    } else if(!want_sleep && screen_sleeping) {
        screen_sleeping = 0;
        backlight_go(settings[S_AUTO_BRIGHT].val ? auto_brightness_target() : pre_sleep_brightness);   /* fade in */
        if(touch && ind) lv_indev_wait_release(ind);   /* swallow the wake tap */
    }
    ss_sync();

    /* auto brightness while awake: only set the target, the 25 ms ramp smooths it */
    if(!screen_sleeping && settings[S_AUTO_BRIGHT].val) backlight_go(auto_brightness_target());
    /* screensaver backlight follows ambient light when enabled */
    if(screen_sleeping && settings[S_SCREENSAVER].val) backlight_go(screensaver_target());

    /* header clock + date: "16:16, ср, 23" (Kyiv) */
    {
        static char last_clock[64] = "";
        static char last_hhmm[8] = "";
        static char last_dbuf[64] = "";
        char cbuf[64], tbuf[8], dbuf[64];
        if(time_known) {
            int hh, mm, wd, md, mon, yr;
            kyiv_hm(&hh, &mm);
            kyiv_ymd(&wd, &md, &mon, &yr);
            static const char * WD_SHORT[7] = {"нд", "пн", "вт", "ср", "чт", "пт", "сб"};
            static const char * WD_FULL[7] = {"Неділя", "Понеділок", "Вівторок", "Середа", "Четвер", "П'ятниця", "Субота"};
            static const char * MON_GEN[12] = {"січня", "лютого", "березня", "квітня", "травня", "червня",
                                               "липня", "серпня", "вересня", "жовтня", "листопада", "грудня"};
            int wi = (wd % 7 + 7) % 7;
            int mi = mon >= 1 && mon <= 12 ? mon - 1 : 0;
            snprintf(tbuf, sizeof tbuf, "%02d:%02d", hh, mm);
            snprintf(cbuf, sizeof cbuf, "%s \u2022 %s, %d", tbuf, WD_SHORT[wi], md);
            snprintf(dbuf, sizeof dbuf, "%s %d %s", WD_FULL[wi], md, MON_GEN[mi]);
        } else { strcpy(cbuf, "--:--"); strcpy(tbuf, "--:--"); strcpy(dbuf, ""); }
        if(strcmp(cbuf, last_clock) != 0) {
            strcpy(last_clock, cbuf);
            lv_label_set_text(title_label, cbuf);
        }
        if(strcmp(tbuf, last_hhmm) != 0) {
            strcpy(last_hhmm, tbuf);
            if(ss_clock) lv_label_set_text(ss_clock, tbuf);
        }
        if(strcmp(dbuf, last_dbuf) != 0) {
            strcpy(last_dbuf, dbuf);
            if(ss_date) lv_label_set_text(ss_date, dbuf);
        }
    }
    ui_update_house_clock();

    theme_check_time();
}

int main(int argc, char ** argv)
{
    lv_init();
    lv_display_t * disp = lv_linux_fbdev_create();
    if(!disp) { fprintf(stderr, "display create failed\n"); return 1; }
    lv_linux_fbdev_set_file(disp, "/dev/fb0");
    printf("display: %dx%d\n", (int)lv_display_get_horizontal_resolution(disp),
           (int)lv_display_get_vertical_resolution(disp));
    fflush(stdout);

    lv_indev_t * indev = lv_evdev_create(LV_INDEV_TYPE_POINTER, "/dev/input/event0");
    if(!indev) fprintf(stderr, "evdev create failed\n");
    else lv_indev_add_event_cb(indev, lp_indev_event_cb, LV_EVENT_ALL, NULL);

    f_small      = load_font("Inter-Medium.ttf", 24, 160);
    f_small_mode = load_font("Inter-Medium.ttf", 20, 128);
    f_small_bold = load_font("Inter-SemiBold.ttf", 24, 160);
    f_label      = load_font("Inter-SemiBold.ttf", 26, 128);
    f_value      = load_font("Inter-SemiBold.ttf", 32, 128);
    f_value_big  = load_font("Inter-SemiBold.ttf", 40, 128);
    f_pct        = load_font("Inter-SemiBold.ttf", 76, 24);
    f_title      = load_font("Inter-SemiBold.ttf", 32, 128);
    f_icons      = load_font("MaterialSymbolsOutlined.ttf", 36, 64);
    f_icons_small = load_font("MaterialSymbolsOutlined.ttf", 24, 64);
    f_grid_off   = load_font("MaterialDesignIcons-subset.ttf", 24, 16);
    f_mdi        = load_font("MaterialDesignIcons-subset.ttf", 28, 32);
    have_grid_tower_icon = (f_grid_off != NULL);
    if(!f_grid_off) f_grid_off = f_icons_small;
    f_state      = load_font("Inter-Medium.ttf", 16, 128);
    f_batt_dir   = load_font("MaterialSymbolsOutlined.ttf", 76, 8);
    f_icons_large = load_font("MaterialSymbolsOutlined.ttf", 48, 48);
    f_icons_huge  = load_font("MaterialSymbolsOutlined.ttf", 80, 8);
    f_weather_icon = load_font("MaterialSymbolsOutlined.ttf", 76, 32);
    f_weather_temp = load_font("Inter-SemiBold.ttf", 46, 64);
    f_ss_clock    = load_font("Inter-SemiBold.ttf", 128, 16);
    f_ss_date     = load_font("Inter-Medium.ttf", 30, 128);
    f_assist_status = load_font("Inter-SemiBold.ttf", 40, 64);
    f_assist_sub    = load_font("Inter-Medium.ttf", 22, 192);
    if(!f_small || !f_title || !f_icons || !f_value) { fprintf(stderr, "fonts failed\n"); return 1; }
    if(!f_value_big) f_value_big = f_value;
    if(!f_small_mode) f_small_mode = f_small;
    if(!f_small_bold) f_small_bold = f_small;
    if(!f_mdi) f_mdi = f_grid_off ? f_grid_off : f_icons;
    if(!f_label) f_label = f_title;
    if(!f_pct) f_pct = f_value;
    if(!f_batt_dir) f_batt_dir = f_icons;
    if(!f_icons_large) f_icons_large = f_icons;
    if(!f_icons_huge) f_icons_huge = f_icons_large;
    if(!f_weather_icon) f_weather_icon = f_icons_huge;
    if(!f_weather_temp) f_weather_temp = f_value_big;
    if(!f_ss_clock) f_ss_clock = f_pct;
    if(!f_ss_date) f_ss_date = f_small;
    if(!f_assist_status) f_assist_status = f_title;
    if(!f_assist_sub) f_assist_sub = f_small;

    ha_load_config();
    ents_load();
    settings_load();
    settings_apply_audio();
    assistant_pipeline_load();
    {
        int m = read_int_file(BL_DIR "max_brightness");
        if(m > 0) backlight_max = m;
        int b = read_int_file(BL_DIR "brightness");
        if(b >= 0) backlight_now = b;
        pre_sleep_brightness = backlight_now >= 0 ? backlight_now : 200;
        FILE * sf = fopen(SENS_LIGHT_SCL, "r");
        if(sf) { float sc = 0.025f; if(fscanf(sf, "%f", &sc) == 1 && sc > 0) lux_scale = sc; fclose(sf); }
    }
    bg_load();
    {
        FILE * tf = fopen(THEME_STATE_FILE, "r");
        if(tf) {
            int c = fgetc(tf);
            if(c == '0') is_dark = false; else if(c == '1') is_dark = true;
            fclose(tf);
        } else {
            is_dark = false;     /* fresh install, no clock yet: don't start with a black frame */
        }
    }
    if(theme_mode == 1) is_dark = false; else if(theme_mode == 2) is_dark = true;
    state_reset_nan();
    build_ui();
    apply_theme();
    update_pv_chart();
    ui_update_values();
    if(ha_enabled) ha_timer = lv_timer_create(ha_timer_cb, 1000, NULL);
    last_activity = lv_tick_get();
    lv_timer_create(sensor_timer_cb, 500, NULL);
    lv_timer_create(bl_ramp_cb, 25, NULL);
    lv_timer_create(assist_ui_timer_cb, 40, NULL);
    theme_check_time();
    theme_write_state();
    hw_mic_init();
    { pthread_t wt; if(pthread_create(&wt, NULL, web_thread, NULL) == 0) pthread_detach(wt); }
    if(ha_enabled) assistant_start(ha_host, ha_port, ha_token, wake_host, wake_port);

    /* debug: open an overlay right at start (lvgl_hello bms|home|inv) */
    if(argc > 1) {
        if(ha_enabled) ha_refresh();
        if(strcmp(argv[1], "bms") == 0) { ha_refresh_bms(); ui_update_bms(); open_overlay(battery_overlay, close_battery_timer); }
        else if(strcmp(argv[1], "home") == 0) { ha_refresh_home(); ui_update_home(); open_overlay(home_power_overlay, close_home_timer); }
        else if(strcmp(argv[1], "inv") == 0) { ha_refresh_inv(); ui_update_inverter(); open_overlay(inverter_overlay, close_inverter_timer); }
        else if(strcmp(argv[1], "wifi") == 0) { ui_update_wifi(); open_overlay(wifi_overlay, close_wifi_timer); }
else if(strcmp(argv[1], "light") == 0) { ha_refresh_light(); ui_update_light(); open_overlay(light_overlay, close_light_timer); }
        else if(strcmp(argv[1], "light_bottom") == 0) { ha_refresh_light(); ui_update_light(); open_overlay(light_overlay, close_light_timer); lv_obj_scroll_to_y(lp_scroll, 430, LV_ANIM_OFF); }
        else if(strcmp(argv[1], "light_end") == 0) { ha_refresh_light(); ui_update_light(); open_overlay(light_overlay, close_light_timer); lv_obj_scroll_to_y(lp_scroll, 820, LV_ANIM_OFF); }
        else if(strcmp(argv[1], "curtain") == 0) { ha_refresh_curtain(); ui_update_curtain(); open_overlay(curtain_overlay, close_curtain_timer); }
        else if(strcmp(argv[1], "curtain_night") == 0) { curtain_force_night = true; ha_refresh_curtain(); ui_update_curtain(); open_overlay(curtain_overlay, close_curtain_timer); }
        else if(strcmp(argv[1], "curtain_open") == 0) { curtain_preview_pos = 100; ha_refresh_curtain(); ui_update_curtain(); open_overlay(curtain_overlay, close_curtain_timer); }
        else if(strcmp(argv[1], "curtain_open_night") == 0) { curtain_preview_pos = 100; curtain_force_night = true; ha_refresh_curtain(); ui_update_curtain(); open_overlay(curtain_overlay, close_curtain_timer); }
        else if(strcmp(argv[1], "curtain_half") == 0) { curtain_pos = 50; snprintf(curtain_state, sizeof curtain_state, "open"); ui_update_curtain(); open_overlay(curtain_overlay, close_curtain_timer); }
else if(strcmp(argv[1], "house") == 0) { house_refresh_all(); open_overlay(house_overlay, close_house_timer); }
        else if(strcmp(argv[1], "house_lights") == 0) { house_refresh_states(); ui_update_house_lights(); open_overlay(home_lights_overlay, close_home_lights_timer); }
        else if(strcmp(argv[1], "anim") == 0) { if(ha_timer) lv_timer_pause(ha_timer); lv_label_set_text(batt_dir_icon, "\uE5D8"); lv_obj_set_style_text_color(batt_dir_icon, lv_color_hex(COL_GREEN), 0); charge_anim_set(1); }
        else if(strcmp(argv[1], "animdown") == 0) { if(ha_timer) lv_timer_pause(ha_timer); lv_label_set_text(batt_dir_icon, "\uE5DB"); lv_obj_set_style_text_color(batt_dir_icon, lv_color_hex(COL_RED), 0); charge_anim_set(-1); }
        else if(strcmp(argv[1], "assist") == 0) { assistant_ui_set_state(ASSIST_UI_LISTENING); assistant_ui_set_heard("Яка зараз погода?"); }
        else if(strcmp(argv[1], "assist2") == 0) { assistant_ui_set_state(ASSIST_UI_THINKING); assistant_ui_set_heard("Яка зараз погода?"); }
        else if(strcmp(argv[1], "assist3") == 0) { assistant_ui_set_state(ASSIST_UI_LISTENING); assistant_ui_set_heard("Яка зараз погода?"); assistant_ui_set_answer("Зараз у Києві похмуро, +2 градуси."); assistant_ui_set_state(ASSIST_UI_SPEAKING); }
        else if(strcmp(argv[1], "assist4") == 0) { assistant_ui_set_state(ASSIST_UI_LISTENING); assistant_ui_set_heard("Не почув, спробуй ще"); assistant_ui_set_state(ASSIST_UI_ERROR); }
    }

    while(1) {
        uint32_t d = lv_timer_handler();
        if(d < 2) d = 2;
        if(d > 20) d = 20;
        usleep(d * 1000);
    }
    return 0;
}
