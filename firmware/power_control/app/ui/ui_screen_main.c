#include "ui_screen_main.h"

#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "task.h"

#include "goodix_touch.h"
#include "ui_confirm.h"
#include "ui_fault_text.h"
#include "ui_numpad.h"
#include "ui_theme.h"
#include "touch_lvgl.h"

#include <stdbool.h>
#include <stdint.h>

#define UI_SETPOINT_MIN_KV       0.0f
#define UI_SETPOINT_MAX_KV       5.0f
#define UI_SETPOINT_SCALE        10000
#define UI_SETPOINT_MIN_UNITS    0
#define UI_SETPOINT_MAX_UNITS    (5 * UI_SETPOINT_SCALE)
#define UI_SETPOINT_STEP_UNITS   (UI_SETPOINT_SCALE / 10)
#define UI_FEEDBACK_SCALE        100000
#define UI_DAC_SCALE             100000

#define UI_TREND_POINTS 150U
#define UI_TREND_MAX_MV 5000

/* Slider edits are echoed back from the control task; ignore incoming values
 * for a short while after a touch so the knob does not jump under the finger. */
#define UI_SLIDER_HOLD_MS 700U

typedef struct
{
  lv_obj_t *status_dot;
  lv_obj_t *status_text;
  lv_obj_t *uptime_label;

  lv_obj_t *banner;
  lv_obj_t *banner_code;
  lv_obj_t *banner_text;

  lv_obj_t *feedback_value;
  lv_obj_t *current_value;
  lv_obj_t *feedback_bar;
  lv_obj_t *setpoint_value;
  lv_obj_t *dac_value;
  lv_obj_t *error_value;
  lv_obj_t *setpoint_slider;
  lv_obj_t *power_switch;
  lv_obj_t *power_state_label;
  lv_obj_t *mode_indicator;
  lv_obj_t *mode_state_label;

  lv_obj_t *trend_chart;
  lv_chart_series_t *trend_setpoint;
  lv_chart_series_t *trend_feedback;
  lv_obj_t *trend_readout;

  lv_obj_t *diag_fault_list[UI_FAULT_TEXT_COUNT];
  lv_obj_t *diag_touch_label;
  lv_obj_t *diag_heap_label;
  lv_obj_t *diag_stack_label;
  lv_obj_t *diag_raw_label;

  uint32_t slider_touch_tick;
  bool created;
} ui_main_t;

static ui_main_t ui;

static void ui_build_header(lv_obj_t *parent);
static void ui_build_banner(lv_obj_t *parent);
static void ui_build_monitor_page(lv_obj_t *page);
static void ui_build_trend_page(lv_obj_t *page);
static void ui_build_diag_page(lv_obj_t *page);

static void ui_setpoint_slider_event(lv_event_t *event);
static void ui_setpoint_step_event(lv_event_t *event);
static void ui_numpad_button_event(lv_event_t *event);
static void ui_power_switch_event(lv_event_t *event);
static void ui_banner_ack_event(lv_event_t *event);
static void ui_numpad_accepted(float value_kv, void *user_data);
static void ui_enable_confirmed(void *user_data);

static lv_obj_t *ui_metric_create(lv_obj_t *parent,
                                  const char *caption,
                                  const char *initial,
                                  const lv_font_t *font,
                                  lv_color_t color);
static void ui_apply_banner(uint32_t fault_flags, bool loop_enabled);
static void ui_apply_status(bool loop_enabled, uint32_t fault_flags);
static int32_t ui_kv_to_millivolt_scale(float kv);
static int32_t ui_kv_to_setpoint_units(float kv);
static int32_t ui_clamp_setpoint_units(int32_t units);
static int32_t ui_float_to_nonnegative_units(float value, int32_t scale);
static bool ui_modal_active(void);

void ui_screen_main_create(lv_display_t *display)
{
  lv_obj_t *screen = NULL;
  lv_obj_t *tabview = NULL;
  lv_obj_t *tab_bar = NULL;
  lv_obj_t *monitor_page = NULL;
  lv_obj_t *trend_page = NULL;
  lv_obj_t *diag_page = NULL;

  if (display == NULL || ui.created)
  {
    return;
  }

  screen = lv_display_get_screen_active(display);
  if (screen == NULL)
  {
    return;
  }

  lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(screen, 0, 0);
  lv_obj_set_style_pad_row(screen, 0, 0);

  ui_build_header(screen);
  ui_build_banner(screen);

  tabview = lv_tabview_create(screen);
  lv_tabview_set_tab_bar_size(tabview, UI_TABBAR_HEIGHT);
  lv_obj_set_width(tabview, LV_PCT(100));
  lv_obj_set_flex_grow(tabview, 1);
  lv_obj_set_style_bg_color(tabview, UI_COLOR_BG, 0);
  lv_obj_set_style_bg_opa(tabview, LV_OPA_COVER, 0);

  tab_bar = lv_tabview_get_tab_bar(tabview);
  if (tab_bar != NULL)
  {
    lv_obj_set_style_bg_color(tab_bar, UI_COLOR_SURFACE, 0);
    lv_obj_set_style_bg_opa(tab_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(tab_bar, UI_FONT_BODY, 0);
    lv_obj_set_style_text_color(tab_bar, UI_COLOR_TEXT_DIM, 0);
    lv_obj_set_style_border_width(tab_bar, 0, 0);
  }

  monitor_page = lv_tabview_add_tab(tabview, "MONITOR");
  trend_page = lv_tabview_add_tab(tabview, "TREND");
  diag_page = lv_tabview_add_tab(tabview, "DIAGNOSTICS");

  ui_build_monitor_page(monitor_page);
  ui_build_trend_page(trend_page);
  ui_build_diag_page(diag_page);

  ui.created = true;
}

static void ui_build_header(lv_obj_t *parent)
{
  lv_obj_t *header = lv_obj_create(parent);
  lv_obj_t *title = NULL;
  lv_obj_t *spacer = NULL;

  lv_obj_remove_style_all(header);
  lv_obj_set_size(header, LV_PCT(100), UI_HEADER_HEIGHT);
  lv_obj_set_style_bg_color(header, UI_COLOR_SURFACE, 0);
  lv_obj_set_style_bg_opa(header, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(header, UI_GAP_LG, 0);
  lv_obj_set_style_pad_gap(header, UI_GAP_MD, 0);
  lv_obj_set_style_border_side(header, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_color(header, UI_COLOR_BORDER, 0);
  lv_obj_set_style_border_width(header, 1, 0);
  lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(header, LV_OBJ_FLAG_SCROLLABLE);

  title = lv_label_create(header);
  lv_label_set_text(title, "HV SUPPLY CONTROL");
  lv_obj_set_style_text_font(title, UI_FONT_H1, 0);
  lv_obj_set_style_text_color(title, UI_COLOR_TEXT, 0);
  lv_obj_set_style_text_letter_space(title, 1, 0);

  spacer = lv_obj_create(header);
  lv_obj_remove_style_all(spacer);
  lv_obj_set_height(spacer, 1);
  lv_obj_set_flex_grow(spacer, 1);

  ui.status_dot = lv_led_create(header);
  lv_obj_set_size(ui.status_dot, 14, 14);
  lv_led_set_color(ui.status_dot, UI_COLOR_IDLE);
  lv_led_set_brightness(ui.status_dot, 255);

  ui.status_text = lv_label_create(header);
  lv_label_set_text(ui.status_text, "STANDBY");
  lv_obj_set_style_text_font(ui.status_text, UI_FONT_BODY, 0);
  lv_obj_set_style_text_color(ui.status_text, UI_COLOR_TEXT_DIM, 0);

  ui.uptime_label = lv_label_create(header);
  lv_label_set_text(ui.uptime_label, "00:00:00");
  lv_obj_set_style_text_font(ui.uptime_label, UI_FONT_BODY, 0);
  lv_obj_set_style_text_color(ui.uptime_label, UI_COLOR_TEXT_DIM, 0);
}

static void ui_build_banner(lv_obj_t *parent)
{
  lv_obj_t *icon = NULL;
  lv_obj_t *ack_button = NULL;

  ui.banner = lv_obj_create(parent);
  lv_obj_remove_style_all(ui.banner);
  lv_obj_set_size(ui.banner, LV_PCT(100), UI_BANNER_HEIGHT);
  lv_obj_set_style_bg_color(ui.banner, UI_COLOR_FAULT, 0);
  lv_obj_set_style_bg_opa(ui.banner, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(ui.banner, UI_GAP_LG, 0);
  lv_obj_set_style_pad_gap(ui.banner, UI_GAP_SM, 0);
  lv_obj_set_flex_flow(ui.banner, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(ui.banner, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(ui.banner, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(ui.banner, LV_OBJ_FLAG_HIDDEN);

  icon = lv_label_create(ui.banner);
  lv_label_set_text(icon, LV_SYMBOL_WARNING);
  lv_obj_set_style_text_color(icon, UI_COLOR_TEXT, 0);

  ui.banner_code = lv_label_create(ui.banner);
  lv_label_set_text(ui.banner_code, "E00");
  lv_obj_set_style_text_font(ui.banner_code, UI_FONT_BODY, 0);
  lv_obj_set_style_text_color(ui.banner_code, UI_COLOR_TEXT, 0);

  ui.banner_text = lv_label_create(ui.banner);
  lv_label_set_text(ui.banner_text, "");
  lv_label_set_long_mode(ui.banner_text, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_flex_grow(ui.banner_text, 1);
  lv_obj_set_style_text_font(ui.banner_text, UI_FONT_CAPTION, 0);
  lv_obj_set_style_text_color(ui.banner_text, UI_COLOR_TEXT, 0);

  ack_button = ui_button_create(ui.banner, "DETAILS", UI_BUTTON_NEUTRAL, UI_FONT_MICRO, NULL);
  lv_obj_set_size(ack_button, 92, 28);
  lv_obj_set_style_min_height(ack_button, 28, 0);
  lv_obj_add_event_cb(ack_button, ui_banner_ack_event, LV_EVENT_CLICKED, NULL);
}

static void ui_build_monitor_page(lv_obj_t *page)
{
  lv_obj_t *row = NULL;
  lv_obj_t *readout_card = NULL;
  lv_obj_t *side_column = NULL;
  lv_obj_t *control_card = NULL;
  lv_obj_t *control_header = NULL;
  lv_obj_t *mode_status = NULL;
  lv_obj_t *step_row = NULL;
  lv_obj_t *minus_button = NULL;
  lv_obj_t *plus_button = NULL;
  lv_obj_t *keypad_button = NULL;
  lv_obj_t *power_control = NULL;

  if (page == NULL)
  {
    return;
  }

  lv_obj_set_style_pad_all(page, UI_GAP_MD, 0);
  lv_obj_set_style_pad_gap(page, UI_GAP_MD, 0);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);

  /* Top row: big feedback readout on the left, secondary metrics on the right. */
  row = lv_obj_create(page);
  lv_obj_remove_style_all(row);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_flex_grow(row, 1);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_gap(row, UI_GAP_MD, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

  readout_card = ui_card_create(row);
  lv_obj_set_height(readout_card, LV_PCT(100));
  lv_obj_set_flex_grow(readout_card, 2);
  lv_obj_set_flex_flow(readout_card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_gap(readout_card, UI_GAP_XS, 0);
  lv_obj_set_flex_align(readout_card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  (void)ui_caption_create(readout_card, "OUTPUT VOLTAGE");

  ui.feedback_value = lv_label_create(readout_card);
  lv_label_set_text(ui.feedback_value, "0.00000 kV");
  lv_obj_set_style_text_font(ui.feedback_value, UI_FONT_READOUT, 0);
  lv_obj_set_style_text_color(ui.feedback_value, UI_COLOR_FEEDBACK, 0);

  (void)ui_caption_create(readout_card, "OUTPUT CURRENT");

  ui.current_value = lv_label_create(readout_card);
  lv_label_set_text(ui.current_value, "0.000 mA");
  lv_obj_set_style_text_font(ui.current_value, UI_FONT_VALUE, 0);
  lv_obj_set_style_text_color(ui.current_value, UI_COLOR_TEXT, 0);

  /* Absorbs leftover height so the bar stays pinned to the card bottom. */
  {
    lv_obj_t *spacer = lv_obj_create(readout_card);
    lv_obj_remove_style_all(spacer);
    lv_obj_set_width(spacer, 1);
    lv_obj_set_flex_grow(spacer, 1);
  }

  ui.feedback_bar = lv_bar_create(readout_card);
  lv_obj_set_size(ui.feedback_bar, LV_PCT(100), 12);
  lv_bar_set_range(ui.feedback_bar, UI_SETPOINT_MIN_UNITS, UI_SETPOINT_MAX_UNITS);
  lv_bar_set_value(ui.feedback_bar, 0, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(ui.feedback_bar, UI_COLOR_SURFACE_ALT, 0);
  lv_obj_set_style_bg_color(ui.feedback_bar, UI_COLOR_FEEDBACK, LV_PART_INDICATOR);
  lv_obj_set_style_radius(ui.feedback_bar, 6, 0);
  lv_obj_set_style_radius(ui.feedback_bar, 6, LV_PART_INDICATOR);

  side_column = lv_obj_create(row);
  lv_obj_remove_style_all(side_column);
  lv_obj_set_height(side_column, LV_PCT(100));
  lv_obj_set_flex_grow(side_column, 1);
  lv_obj_set_flex_flow(side_column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_gap(side_column, UI_GAP_SM, 0);
  lv_obj_remove_flag(side_column, LV_OBJ_FLAG_SCROLLABLE);

  /* Font sizes chosen so all three cards still fit when the 40 px alarm
   * banner pushes the row down. */
  ui.setpoint_value = ui_metric_create(side_column, "SETPOINT", "0.0000 kV", UI_FONT_VALUE, UI_COLOR_SETPOINT);
  ui.dac_value = ui_metric_create(side_column, "DAC OUTPUT", "0.00000 V", UI_FONT_H2, UI_COLOR_TEXT);
  ui.error_value = ui_metric_create(side_column, "ERROR", "0.000 kV", UI_FONT_H2, UI_COLOR_TEXT_DIM);

  /* Bottom row: setpoint controls and the HV enable interlock. */
  control_card = ui_card_create(page);
  lv_obj_set_size(control_card, LV_PCT(100), 132);
  lv_obj_set_flex_flow(control_card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_gap(control_card, UI_GAP_SM, 0);

  control_header = lv_obj_create(control_card);
  lv_obj_remove_style_all(control_header);
  lv_obj_set_size(control_header, LV_PCT(100), 18);
  lv_obj_set_flex_flow(control_header, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(control_header, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(control_header, LV_OBJ_FLAG_SCROLLABLE);

  (void)ui_caption_create(control_header, "SETPOINT ADJUST");

  mode_status = lv_obj_create(control_header);
  lv_obj_remove_style_all(mode_status);
  lv_obj_set_height(mode_status, LV_PCT(100));
  lv_obj_set_flex_flow(mode_status, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(mode_status, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_gap(mode_status, UI_GAP_SM, 0);
  lv_obj_remove_flag(mode_status, LV_OBJ_FLAG_SCROLLABLE);

  ui.mode_state_label = lv_label_create(mode_status);
  lv_label_set_text(ui.mode_state_label, "MODE CV");
  lv_obj_set_style_text_font(ui.mode_state_label, UI_FONT_MICRO, 0);
  lv_obj_set_style_text_color(ui.mode_state_label, UI_COLOR_TEXT_DIM, 0);

  ui.mode_indicator = lv_led_create(mode_status);
  lv_obj_set_size(ui.mode_indicator, 14, 14);
  lv_led_set_color(ui.mode_indicator, UI_COLOR_FEEDBACK);
  lv_led_set_brightness(ui.mode_indicator, 255);

  ui.setpoint_slider = lv_slider_create(control_card);
  lv_obj_set_size(ui.setpoint_slider, LV_PCT(100), 22);
  lv_slider_set_range(ui.setpoint_slider, UI_SETPOINT_MIN_UNITS, UI_SETPOINT_MAX_UNITS);
  lv_slider_set_value(ui.setpoint_slider, UI_SETPOINT_MIN_UNITS, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(ui.setpoint_slider, UI_COLOR_SURFACE_ALT, 0);
  lv_obj_set_style_bg_color(ui.setpoint_slider, UI_COLOR_SETPOINT, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(ui.setpoint_slider, UI_COLOR_TEXT, LV_PART_KNOB);
  lv_obj_set_style_pad_all(ui.setpoint_slider, 6, LV_PART_KNOB);
  lv_obj_add_event_cb(ui.setpoint_slider, ui_setpoint_slider_event, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(ui.setpoint_slider, ui_setpoint_slider_event, LV_EVENT_PRESSING, NULL);

  step_row = lv_obj_create(control_card);
  lv_obj_remove_style_all(step_row);
  lv_obj_set_size(step_row, LV_PCT(100), 48);
  lv_obj_set_flex_flow(step_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_gap(step_row, UI_GAP_SM, 0);
  lv_obj_remove_flag(step_row, LV_OBJ_FLAG_SCROLLABLE);

  minus_button = ui_button_create(step_row, LV_SYMBOL_MINUS " 0.10", UI_BUTTON_NEUTRAL, UI_FONT_BODY, NULL);
  lv_obj_set_size(minus_button, 132, LV_PCT(100));
  lv_obj_add_event_cb(minus_button,
                      ui_setpoint_step_event,
                      LV_EVENT_CLICKED,
                      (void *)(intptr_t)(-UI_SETPOINT_STEP_UNITS));

  plus_button = ui_button_create(step_row, LV_SYMBOL_PLUS " 0.10", UI_BUTTON_NEUTRAL, UI_FONT_BODY, NULL);
  lv_obj_set_size(plus_button, 132, LV_PCT(100));
  lv_obj_add_event_cb(plus_button,
                      ui_setpoint_step_event,
                      LV_EVENT_CLICKED,
                      (void *)(intptr_t)UI_SETPOINT_STEP_UNITS);

  keypad_button = ui_button_create(step_row, LV_SYMBOL_EDIT "  KEYPAD", UI_BUTTON_PRIMARY, UI_FONT_BODY, NULL);
  lv_obj_set_height(keypad_button, LV_PCT(100));
  lv_obj_set_flex_grow(keypad_button, 1);
  lv_obj_add_event_cb(keypad_button, ui_numpad_button_event, LV_EVENT_CLICKED, NULL);

  power_control = lv_obj_create(step_row);
  lv_obj_remove_style_all(power_control);
  lv_obj_set_size(power_control, 168, LV_PCT(100));
  lv_obj_set_flex_flow(power_control, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(power_control, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(power_control, LV_OBJ_FLAG_SCROLLABLE);

  ui.power_state_label = lv_label_create(power_control);
  lv_label_set_text(ui.power_state_label, "POWER OFF");
  lv_obj_set_style_text_font(ui.power_state_label, UI_FONT_CAPTION, 0);
  lv_obj_set_style_text_color(ui.power_state_label, UI_COLOR_TEXT_DIM, 0);

  ui.power_switch = lv_switch_create(power_control);
  lv_obj_set_size(ui.power_switch, 58, 32);
  lv_obj_set_style_bg_color(ui.power_switch, UI_COLOR_SURFACE_ALT, LV_PART_MAIN);
  lv_obj_set_style_bg_color(ui.power_switch, UI_COLOR_RUN, LV_PART_INDICATOR | LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(ui.power_switch, UI_COLOR_TEXT, LV_PART_KNOB);
  lv_obj_remove_state(ui.power_switch, LV_STATE_CHECKED);
  lv_obj_add_event_cb(ui.power_switch, ui_power_switch_event, LV_EVENT_VALUE_CHANGED, NULL);
}

static void ui_build_trend_page(lv_obj_t *page)
{
  lv_obj_t *card = NULL;
  lv_obj_t *legend_row = NULL;
  lv_obj_t *setpoint_key = NULL;
  lv_obj_t *feedback_key = NULL;

  if (page == NULL)
  {
    return;
  }

  lv_obj_set_style_pad_all(page, UI_GAP_MD, 0);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_gap(page, UI_GAP_SM, 0);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);

  card = ui_card_create(page);
  lv_obj_set_width(card, LV_PCT(100));
  lv_obj_set_flex_grow(card, 1);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_gap(card, UI_GAP_SM, 0);

  legend_row = lv_obj_create(card);
  lv_obj_remove_style_all(legend_row);
  lv_obj_set_size(legend_row, LV_PCT(100), 22);
  lv_obj_set_flex_flow(legend_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(legend_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_gap(legend_row, UI_GAP_LG, 0);
  lv_obj_remove_flag(legend_row, LV_OBJ_FLAG_SCROLLABLE);

  setpoint_key = lv_label_create(legend_row);
  lv_label_set_text(setpoint_key, LV_SYMBOL_MINUS " SETPOINT");
  lv_obj_set_style_text_font(setpoint_key, UI_FONT_CAPTION, 0);
  lv_obj_set_style_text_color(setpoint_key, UI_COLOR_SETPOINT, 0);

  feedback_key = lv_label_create(legend_row);
  lv_label_set_text(feedback_key, LV_SYMBOL_MINUS " FEEDBACK");
  lv_obj_set_style_text_font(feedback_key, UI_FONT_CAPTION, 0);
  lv_obj_set_style_text_color(feedback_key, UI_COLOR_FEEDBACK, 0);

  ui.trend_readout = lv_label_create(legend_row);
  lv_label_set_text(ui.trend_readout, "");
  lv_obj_set_style_text_font(ui.trend_readout, UI_FONT_CAPTION, 0);
  lv_obj_set_style_text_color(ui.trend_readout, UI_COLOR_TEXT_DIM, 0);
  lv_obj_set_flex_grow(ui.trend_readout, 1);
  lv_obj_set_style_text_align(ui.trend_readout, LV_TEXT_ALIGN_RIGHT, 0);

  ui.trend_chart = lv_chart_create(card);
  lv_obj_set_width(ui.trend_chart, LV_PCT(100));
  lv_obj_set_flex_grow(ui.trend_chart, 1);
  lv_chart_set_type(ui.trend_chart, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(ui.trend_chart, UI_TREND_POINTS);
  lv_chart_set_update_mode(ui.trend_chart, LV_CHART_UPDATE_MODE_SHIFT);
  lv_chart_set_axis_range(ui.trend_chart, LV_CHART_AXIS_PRIMARY_Y, 0, UI_TREND_MAX_MV);
  lv_chart_set_div_line_count(ui.trend_chart, 5U, 10U);
  lv_obj_set_style_bg_color(ui.trend_chart, UI_COLOR_BG, 0);
  lv_obj_set_style_bg_opa(ui.trend_chart, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(ui.trend_chart, UI_COLOR_BORDER, 0);
  lv_obj_set_style_border_width(ui.trend_chart, 1, 0);
  lv_obj_set_style_line_color(ui.trend_chart, UI_COLOR_BORDER, LV_PART_ITEMS);
  lv_obj_set_style_radius(ui.trend_chart, 6, 0);
  lv_obj_set_style_pad_all(ui.trend_chart, UI_GAP_SM, 0);
  lv_obj_set_style_size(ui.trend_chart, 0, 0, LV_PART_INDICATOR);
  lv_obj_set_style_line_width(ui.trend_chart, 2, LV_PART_ITEMS);

  ui.trend_setpoint = lv_chart_add_series(ui.trend_chart, UI_COLOR_SETPOINT, LV_CHART_AXIS_PRIMARY_Y);
  ui.trend_feedback = lv_chart_add_series(ui.trend_chart, UI_COLOR_FEEDBACK, LV_CHART_AXIS_PRIMARY_Y);
  if (ui.trend_setpoint != NULL)
  {
    lv_chart_set_all_values(ui.trend_chart, ui.trend_setpoint, LV_CHART_POINT_NONE);
  }
  if (ui.trend_feedback != NULL)
  {
    lv_chart_set_all_values(ui.trend_chart, ui.trend_feedback, LV_CHART_POINT_NONE);
  }
}

static void ui_build_diag_page(lv_obj_t *page)
{
  lv_obj_t *row = NULL;
  lv_obj_t *fault_card = NULL;
  lv_obj_t *system_card = NULL;

  if (page == NULL)
  {
    return;
  }

  lv_obj_set_style_pad_all(page, UI_GAP_MD, 0);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);

  row = lv_obj_create(page);
  lv_obj_remove_style_all(row);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_flex_grow(row, 1);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_gap(row, UI_GAP_MD, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

  fault_card = ui_card_create(row);
  lv_obj_set_height(fault_card, LV_PCT(100));
  lv_obj_set_flex_grow(fault_card, 3);
  lv_obj_set_flex_flow(fault_card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_gap(fault_card, UI_GAP_XS, 0);

  (void)ui_caption_create(fault_card, "FAULT REGISTER");

  for (size_t i = 0U; i < UI_FAULT_TEXT_COUNT; ++i)
  {
    const ui_fault_descriptor_t *descriptor = ui_fault_descriptor_at(i);

    ui.diag_fault_list[i] = lv_label_create(fault_card);
    lv_obj_set_width(ui.diag_fault_list[i], LV_PCT(100));
    lv_obj_set_style_text_font(ui.diag_fault_list[i], UI_FONT_CAPTION, 0);
    lv_obj_set_style_text_color(ui.diag_fault_list[i], UI_COLOR_TEXT_DIM, 0);
    lv_label_set_text_fmt(ui.diag_fault_list[i],
                          LV_SYMBOL_OK "  %s  %s",
                          (descriptor != NULL) ? descriptor->code : "---",
                          (descriptor != NULL) ? descriptor->summary : "");
  }

  ui.diag_raw_label = lv_label_create(fault_card);
  lv_obj_set_style_text_font(ui.diag_raw_label, UI_FONT_MICRO, 0);
  lv_obj_set_style_text_color(ui.diag_raw_label, UI_COLOR_TEXT_DIM, 0);
  lv_label_set_text(ui.diag_raw_label, "RAW 0x00000000");

  system_card = ui_card_create(row);
  lv_obj_set_height(system_card, LV_PCT(100));
  lv_obj_set_flex_grow(system_card, 2);
  lv_obj_set_flex_flow(system_card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_gap(system_card, UI_GAP_SM, 0);

  (void)ui_caption_create(system_card, "SYSTEM");

  ui.diag_touch_label = lv_label_create(system_card);
  lv_label_set_long_mode(ui.diag_touch_label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(ui.diag_touch_label, LV_PCT(100));
  lv_obj_set_style_text_font(ui.diag_touch_label, UI_FONT_MICRO, 0);
  lv_obj_set_style_text_color(ui.diag_touch_label, UI_COLOR_TEXT_DIM, 0);
  lv_label_set_text(ui.diag_touch_label, "Touch: waiting");

  ui.diag_heap_label = lv_label_create(system_card);
  lv_label_set_long_mode(ui.diag_heap_label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(ui.diag_heap_label, LV_PCT(100));
  lv_obj_set_style_text_font(ui.diag_heap_label, UI_FONT_MICRO, 0);
  lv_obj_set_style_text_color(ui.diag_heap_label, UI_COLOR_TEXT_DIM, 0);
  lv_label_set_text(ui.diag_heap_label, "LVGL heap: n/a");

  /* Stack headroom is the number that actually killed the first build: LVGL
   * renders recursively, so deep widget nesting costs stack, not just RAM. */
  ui.diag_stack_label = lv_label_create(system_card);
  lv_label_set_long_mode(ui.diag_stack_label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(ui.diag_stack_label, LV_PCT(100));
  lv_obj_set_style_text_font(ui.diag_stack_label, UI_FONT_MICRO, 0);
  lv_obj_set_style_text_color(ui.diag_stack_label, UI_COLOR_TEXT_DIM, 0);
  lv_label_set_text(ui.diag_stack_label, "Stack: n/a");
}

static lv_obj_t *ui_metric_create(lv_obj_t *parent,
                                  const char *caption,
                                  const char *initial,
                                  const lv_font_t *font,
                                  lv_color_t color)
{
  lv_obj_t *card = ui_card_create(parent);
  lv_obj_t *value = NULL;

  lv_obj_set_width(card, LV_PCT(100));
  lv_obj_set_flex_grow(card, 1);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  /* Tight padding: the three side cards share 174 px in the worst case
   * (alarm banner visible), and the 26 px setpoint value needs 52 of it. */
  lv_obj_set_style_pad_all(card, UI_GAP_XS, 0);
  lv_obj_set_style_pad_row(card, 0, 0);

  {
    /* Micro caption keeps all three cards legible when the alarm banner is up
     * and the row loses 40 px. */
    lv_obj_t *label = ui_caption_create(card, caption);
    lv_obj_set_style_text_font(label, UI_FONT_MICRO, 0);
  }

  value = lv_label_create(card);
  lv_label_set_text(value, (initial != NULL) ? initial : "");
  lv_obj_set_style_text_font(value, (font != NULL) ? font : UI_FONT_H1, 0);
  lv_obj_set_style_text_color(value, color, 0);

  return value;
}

void ui_screen_main_update(const control_snapshot_t *snapshot)
{
  int32_t setpoint_units = 0;
  int32_t feedback_units = 0;
  int32_t dac_units = 0;
  int32_t feedback_mv = 0;
  int32_t setpoint_mv = 0;
  int32_t error_mv = 0;
  int32_t current_ua = 0;

  if (!ui.created || snapshot == NULL)
  {
    return;
  }

  setpoint_units = ui_kv_to_setpoint_units(snapshot->reference_kv);
  feedback_units = ui_float_to_nonnegative_units(snapshot->feedback_kv, UI_FEEDBACK_SCALE);
  dac_units = ui_float_to_nonnegative_units(snapshot->dac_volts, UI_DAC_SCALE);
  setpoint_mv = ui_kv_to_millivolt_scale(snapshot->reference_kv);
  feedback_mv = ui_kv_to_millivolt_scale(snapshot->feedback_kv);
  error_mv = setpoint_mv - feedback_mv;
  current_ua = (int32_t)((snapshot->feedback_ma * 1000.0f) + 0.5f);

  ui_apply_status(snapshot->loop_enabled, snapshot->fault_flags);
  ui_apply_banner(snapshot->fault_flags, snapshot->loop_enabled);

  if (ui.feedback_value != NULL)
  {
    lv_label_set_text_fmt(ui.feedback_value,
                          "%ld.%05ld kV",
                          (long)(feedback_units / UI_FEEDBACK_SCALE),
                          (long)(feedback_units % UI_FEEDBACK_SCALE));
  }

  if (ui.feedback_bar != NULL)
  {
    lv_bar_set_value(ui.feedback_bar, ui_kv_to_setpoint_units(snapshot->feedback_kv), LV_ANIM_OFF);
  }

  if (ui.current_value != NULL)
  {
    lv_label_set_text_fmt(ui.current_value,
                          "%ld.%03ld mA",
                          (long)(current_ua / 1000),
                          (long)(current_ua % 1000));
  }

  if (ui.setpoint_value != NULL)
  {
    lv_label_set_text_fmt(ui.setpoint_value,
                          "%ld.%04ld kV",
                          (long)(setpoint_units / UI_SETPOINT_SCALE),
                          (long)(setpoint_units % UI_SETPOINT_SCALE));
  }

  if (ui.dac_value != NULL)
  {
    lv_label_set_text_fmt(ui.dac_value,
                          "%ld.%05ld V",
                          (long)(dac_units / UI_DAC_SCALE),
                          (long)(dac_units % UI_DAC_SCALE));
  }

  if (ui.error_value != NULL)
  {
    const int32_t magnitude = (error_mv < 0) ? -error_mv : error_mv;

    lv_label_set_text_fmt(ui.error_value,
                          "%s%ld.%03ld kV",
                          (error_mv < 0) ? "-" : "+",
                          (long)(magnitude / 1000),
                          (long)(magnitude % 1000));
    lv_obj_set_style_text_color(ui.error_value,
                                (magnitude > 100) ? UI_COLOR_WARN : UI_COLOR_TEXT_DIM,
                                0);
  }

  /* Do not fight the operator: skip the echo while the knob is being dragged. */
  if (ui.setpoint_slider != NULL && !ui_modal_active() &&
      lv_tick_elaps(ui.slider_touch_tick) > UI_SLIDER_HOLD_MS &&
      lv_slider_get_value(ui.setpoint_slider) != setpoint_units)
  {
    lv_slider_set_value(ui.setpoint_slider, setpoint_units, LV_ANIM_OFF);
  }

  if (ui.power_switch != NULL && ui.power_state_label != NULL)
  {
    const bool blocked = (snapshot->fault_flags != CONTROL_FAULT_NONE);

    if (snapshot->loop_enabled)
    {
      lv_obj_add_state(ui.power_switch, LV_STATE_CHECKED);
    }
    else
    {
      lv_obj_remove_state(ui.power_switch, LV_STATE_CHECKED);
    }
    lv_label_set_text(ui.power_state_label, snapshot->loop_enabled ? "POWER ON" : "POWER OFF");
    lv_obj_set_style_text_color(ui.power_state_label,
                                snapshot->loop_enabled ? UI_COLOR_RUN : UI_COLOR_TEXT_DIM,
                                0);

    /* Keep re-enable blocked while any fault is active. Recoverable ADC faults
     * release this interlock only after reset, configuration and input checks. */
    if (blocked && !snapshot->loop_enabled)
    {
      lv_obj_add_state(ui.power_switch, LV_STATE_DISABLED);
    }
    else
    {
      lv_obj_remove_state(ui.power_switch, LV_STATE_DISABLED);
    }
  }

  if (ui.mode_indicator != NULL && ui.mode_state_label != NULL)
  {
    lv_label_set_text(ui.mode_state_label, snapshot->constant_current_mode ? "MODE CC" : "MODE CV");
    lv_obj_set_style_text_color(ui.mode_state_label,
                                snapshot->constant_current_mode ? UI_COLOR_WARN : UI_COLOR_TEXT_DIM,
                                0);
    lv_led_set_color(ui.mode_indicator,
                     snapshot->constant_current_mode ? UI_COLOR_WARN : UI_COLOR_FEEDBACK);
  }

  if (ui.trend_chart != NULL && ui.trend_setpoint != NULL)
  {
    lv_chart_set_next_value(ui.trend_chart, ui.trend_setpoint, setpoint_mv);
  }
  if (ui.trend_chart != NULL && ui.trend_feedback != NULL)
  {
    lv_chart_set_next_value(ui.trend_chart, ui.trend_feedback, feedback_mv);
  }

  if (ui.trend_readout != NULL)
  {
    lv_label_set_text_fmt(ui.trend_readout,
                          "SP %ld.%04ld kV   PV %ld.%05ld kV",
                          (long)(setpoint_units / UI_SETPOINT_SCALE),
                          (long)(setpoint_units % UI_SETPOINT_SCALE),
                          (long)(feedback_units / UI_FEEDBACK_SCALE),
                          (long)(feedback_units % UI_FEEDBACK_SCALE));
  }

  if (ui.diag_raw_label != NULL)
  {
    lv_label_set_text_fmt(ui.diag_raw_label,
                          "RAW 0x%08lX   ACTIVE %lu\nADC ERR %lu   REC %lu",
                          (unsigned long)snapshot->fault_flags,
                          (unsigned long)ui_fault_active_count(snapshot->fault_flags),
                          (unsigned long)snapshot->adc_error_count,
                          (unsigned long)snapshot->adc_recovery_count);
  }

  for (size_t i = 0U; i < UI_FAULT_TEXT_COUNT; ++i)
  {
    const ui_fault_descriptor_t *descriptor = ui_fault_descriptor_at(i);
    bool active = false;

    if (ui.diag_fault_list[i] == NULL || descriptor == NULL)
    {
      continue;
    }

    active = ((snapshot->fault_flags & descriptor->mask) != 0U);
    lv_label_set_text_fmt(ui.diag_fault_list[i],
                          "%s  %s  %s",
                          active ? LV_SYMBOL_WARNING : LV_SYMBOL_OK,
                          descriptor->code,
                          active ? descriptor->remedy : descriptor->summary);
    lv_obj_set_style_text_color(ui.diag_fault_list[i],
                                active ? UI_COLOR_FAULT : UI_COLOR_TEXT_DIM,
                                0);
  }
}

void ui_screen_main_update_diagnostics(void)
{
  goodix_touch_diagnostics_t diag = {0};
  lv_mem_monitor_t heap = {0};
  const uint32_t seconds = lv_tick_get() / 1000U;

  if (!ui.created)
  {
    return;
  }

  if (ui.uptime_label != NULL)
  {
    lv_label_set_text_fmt(ui.uptime_label,
                          "%02lu:%02lu:%02lu",
                          (unsigned long)(seconds / 3600U),
                          (unsigned long)((seconds / 60U) % 60U),
                          (unsigned long)(seconds % 60U));
  }

  if (ui.diag_touch_label != NULL)
  {
    goodix_touch_get_diagnostics(&diag);
    lv_label_set_text_fmt(ui.diag_touch_label,
                          "Touch %s   addr 0x%02X   id %s\n"
                          "point %u,%u   raw %u,%u\n"
                          "reads %lu   errors %u   status 0x%02X",
                          touch_lvgl_is_initialized() ? "online" : "offline",
                          diag.address,
                          diag.pid,
                          diag.x,
                          diag.y,
                          diag.raw_x,
                          diag.raw_y,
                          (unsigned long)diag.read_count,
                          diag.error,
                          diag.status);
  }

  if (ui.diag_heap_label != NULL)
  {
    lv_mem_monitor(&heap);
    lv_label_set_text_fmt(ui.diag_heap_label,
                          "LVGL heap %lu%% used\n"
                          "free %lu B   largest %lu B\n"
                          "fragmentation %u%%",
                          (unsigned long)heap.used_pct,
                          (unsigned long)heap.free_size,
                          (unsigned long)heap.free_biggest_size,
                          heap.frag_pct);
  }

  if (ui.diag_stack_label != NULL)
  {
    /* osThreadGetStackSpace reports the unused low-water mark in bytes, so a
     * value trending toward zero means the render recursion is running out of
     * room again. RTOS heap is reported alongside it. */
    lv_label_set_text_fmt(ui.diag_stack_label,
                          "LCD stack free %lu B\n"
                          "RTOS heap free %lu B",
                          (unsigned long)osThreadGetStackSpace(osThreadGetId()),
                          (unsigned long)xPortGetFreeHeapSize());
  }
}

static void ui_apply_status(bool loop_enabled, uint32_t fault_flags)
{
  const bool faulted = (fault_flags != CONTROL_FAULT_NONE);
  lv_color_t color = UI_COLOR_IDLE;
  const char *text = "STANDBY";

  if (faulted)
  {
    color = UI_COLOR_FAULT;
    text = "FAULT";
  }
  else if (loop_enabled)
  {
    color = UI_COLOR_RUN;
    text = "HV LIVE";
  }

  if (ui.status_dot != NULL)
  {
    lv_led_set_color(ui.status_dot, color);
  }

  if (ui.status_text != NULL)
  {
    lv_label_set_text(ui.status_text, text);
    lv_obj_set_style_text_color(ui.status_text, color, 0);
  }
}

static void ui_apply_banner(uint32_t fault_flags, bool loop_enabled)
{
  (void)loop_enabled;

  if (ui.banner == NULL)
  {
    return;
  }

  if (fault_flags == CONTROL_FAULT_NONE)
  {
    lv_obj_add_flag(ui.banner, LV_OBJ_FLAG_HIDDEN);
    return;
  }

  lv_obj_remove_flag(ui.banner, LV_OBJ_FLAG_HIDDEN);

  if (ui.banner_code != NULL)
  {
    const char *code = ui_fault_primary_code(fault_flags);
    lv_label_set_text(ui.banner_code, (code != NULL) ? code : "E00");
  }

  if (ui.banner_text != NULL)
  {
    lv_label_set_text(ui.banner_text, ui_fault_primary_summary(fault_flags));
  }
}

static void ui_setpoint_slider_event(lv_event_t *event)
{
  lv_obj_t *slider = (lv_obj_t *)lv_event_get_target(event);

  if (slider == NULL)
  {
    return;
  }

  ui.slider_touch_tick = lv_tick_get();
  control_set_reference_kv((float)ui_clamp_setpoint_units(lv_slider_get_value(slider)) /
                           (float)UI_SETPOINT_SCALE);
}

static void ui_setpoint_step_event(lv_event_t *event)
{
  const int32_t step = (int32_t)(intptr_t)lv_event_get_user_data(event);
  const int32_t current = ui_kv_to_setpoint_units(control_get_reference_kv());
  const int32_t next = ui_clamp_setpoint_units(current + step);

  control_set_reference_kv((float)next / (float)UI_SETPOINT_SCALE);

  if (ui.setpoint_slider != NULL)
  {
    ui.slider_touch_tick = 0U;
    lv_slider_set_value(ui.setpoint_slider, next, LV_ANIM_ON);
  }
}

static void ui_numpad_button_event(lv_event_t *event)
{
  const ui_numpad_config_t config = {
      .title = "Setpoint",
      .unit = "kV",
      .initial_kv = control_get_reference_kv(),
      .min_kv = UI_SETPOINT_MIN_KV,
      .max_kv = UI_SETPOINT_MAX_KV,
      .decimals = 4U,
      .on_accept = ui_numpad_accepted,
      .user_data = NULL,
  };

  (void)event;

  if (ui_modal_active())
  {
    return;
  }

  (void)ui_numpad_open(&config);
}

static void ui_numpad_accepted(float value_kv, void *user_data)
{
  (void)user_data;

  control_set_reference_kv(value_kv);

  if (ui.setpoint_slider != NULL)
  {
    ui.slider_touch_tick = 0U;
    lv_slider_set_value(ui.setpoint_slider, ui_kv_to_setpoint_units(value_kv), LV_ANIM_ON);
  }
}

static void ui_power_switch_event(lv_event_t *event)
{
  control_snapshot_t snapshot = {0};
  lv_obj_t *power_switch = (lv_obj_t *)lv_event_get_target(event);

  if (power_switch == NULL || ui_modal_active() || !control_get_snapshot(&snapshot))
  {
    return;
  }

  /* Turning HV off must stay immediate: no dialog in the safety-off path. */
  if (!lv_obj_has_state(power_switch, LV_STATE_CHECKED))
  {
    control_set_loop_enabled(false);
    return;
  }

  /* The switch reflects confirmed hardware state, not a pending request. */
  lv_obj_remove_state(power_switch, LV_STATE_CHECKED);

  if (snapshot.fault_flags != CONTROL_FAULT_NONE)
  {
    const ui_confirm_config_t blocked = {
        .title = "Cannot enable output",
        .message = "Clear the active fault before energising the supply.",
        .confirm_text = "UNDERSTOOD",
        .destructive = true,
        .on_confirm = NULL,
        .user_data = NULL,
    };

    (void)ui_confirm_open(&blocked);
    return;
  }

  {
    const int32_t setpoint_units = ui_kv_to_setpoint_units(snapshot.reference_kv);
    static char message[96];
    const ui_confirm_config_t request = {
        .title = "Energise high voltage?",
        .message = message,
        .confirm_text = "ENERGISE",
        .destructive = false,
        .on_confirm = ui_enable_confirmed,
        .user_data = NULL,
    };

    lv_snprintf(message,
                sizeof(message),
                "The output will ramp toward %ld.%04ld kV. Confirm the load is safe to energise.",
                (long)(setpoint_units / UI_SETPOINT_SCALE),
                (long)(setpoint_units % UI_SETPOINT_SCALE));

    (void)ui_confirm_open(&request);
  }
}

static void ui_enable_confirmed(void *user_data)
{
  control_snapshot_t snapshot = {0};

  (void)user_data;

  /* Re-check: a fault may have latched while the dialog was open. */
  if (control_get_snapshot(&snapshot) && snapshot.fault_flags == CONTROL_FAULT_NONE)
  {
    control_set_loop_enabled(true);
  }
}

static void ui_banner_ack_event(lv_event_t *event)
{
  control_snapshot_t snapshot = {0};
  const char *remedy = NULL;

  (void)event;

  if (ui_modal_active() || !control_get_snapshot(&snapshot))
  {
    return;
  }

  remedy = ui_fault_primary_remedy(snapshot.fault_flags);

  {
    const ui_confirm_config_t details = {
        .title = ui_fault_primary_summary(snapshot.fault_flags),
        .message = (remedy != NULL) ? remedy : "The fault is no longer active.",
        .confirm_text = "DISMISS",
        .destructive = true,
        .on_confirm = NULL,
        .user_data = NULL,
    };

    (void)ui_confirm_open(&details);
  }
}

static int32_t ui_kv_to_millivolt_scale(float kv)
{
  const int32_t millivolts = (int32_t)((kv * 1000.0f) + 0.5f);

  if (millivolts < 0)
  {
    return 0;
  }

  if (millivolts > UI_TREND_MAX_MV)
  {
    return UI_TREND_MAX_MV;
  }

  return millivolts;
}

static int32_t ui_kv_to_setpoint_units(float kv)
{
  return ui_clamp_setpoint_units((int32_t)((kv * (float)UI_SETPOINT_SCALE) + 0.5f));
}

static int32_t ui_clamp_setpoint_units(int32_t units)
{
  if (units < UI_SETPOINT_MIN_UNITS)
  {
    return UI_SETPOINT_MIN_UNITS;
  }

  if (units > UI_SETPOINT_MAX_UNITS)
  {
    return UI_SETPOINT_MAX_UNITS;
  }

  return units;
}

static int32_t ui_float_to_nonnegative_units(float value, int32_t scale)
{
  if (value <= 0.0f)
  {
    return 0;
  }

  return (int32_t)((value * (float)scale) + 0.5f);
}

static bool ui_modal_active(void)
{
  return ui_numpad_is_open() || ui_confirm_is_open();
}
