#include "ui_confirm.h"

#include "ui_theme.h"

#include <string.h>

#define UI_CONFIRM_WIDTH  440
#define UI_CONFIRM_HEIGHT 230

typedef struct
{
  lv_obj_t *overlay;
  ui_confirm_config_t config;
  bool open;
} ui_confirm_t;

static ui_confirm_t confirm;

static void ui_confirm_accept_event(lv_event_t *event);
static void ui_confirm_cancel_event(lv_event_t *event);

bool ui_confirm_open(const ui_confirm_config_t *config)
{
  lv_obj_t *dialog = NULL;
  lv_obj_t *icon = NULL;
  lv_obj_t *title = NULL;
  lv_obj_t *message = NULL;
  lv_obj_t *footer = NULL;
  lv_obj_t *cancel_button = NULL;
  lv_obj_t *accept_button = NULL;

  if (config == NULL || confirm.open)
  {
    return false;
  }

  memset(&confirm, 0, sizeof(confirm));
  confirm.config = *config;

  confirm.overlay = lv_obj_create(lv_screen_active());
  lv_obj_remove_style_all(confirm.overlay);
  lv_obj_set_size(confirm.overlay, UI_SCREEN_WIDTH, UI_SCREEN_HEIGHT);
  /* The screen is a flex column; opt out so the overlay covers everything
   * instead of being placed as another flex item. */
  lv_obj_add_flag(confirm.overlay, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_pos(confirm.overlay, 0, 0);
  lv_obj_set_style_bg_color(confirm.overlay, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(confirm.overlay, LV_OPA_70, 0);
  lv_obj_add_flag(confirm.overlay, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(confirm.overlay, LV_OBJ_FLAG_SCROLLABLE);

  dialog = ui_card_create(confirm.overlay);
  lv_obj_set_size(dialog, UI_CONFIRM_WIDTH, UI_CONFIRM_HEIGHT);
  lv_obj_center(dialog);
  lv_obj_set_flex_flow(dialog, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(dialog, UI_GAP_LG, 0);
  lv_obj_set_style_pad_row(dialog, UI_GAP_SM, 0);
  lv_obj_set_style_border_color(dialog, confirm.config.destructive ? UI_COLOR_WARN : UI_COLOR_PRIMARY, 0);
  lv_obj_set_style_border_width(dialog, 2, 0);

  icon = lv_label_create(dialog);
  lv_label_set_text(icon, confirm.config.destructive ? LV_SYMBOL_WARNING : LV_SYMBOL_POWER);
  lv_obj_set_style_text_font(icon, UI_FONT_H1, 0);
  lv_obj_set_style_text_color(icon, confirm.config.destructive ? UI_COLOR_WARN : UI_COLOR_PRIMARY, 0);

  title = lv_label_create(dialog);
  lv_label_set_text(title, (confirm.config.title != NULL) ? confirm.config.title : "Confirm");
  lv_obj_set_style_text_font(title, UI_FONT_H2, 0);
  lv_obj_set_style_text_color(title, UI_COLOR_TEXT, 0);

  message = lv_label_create(dialog);
  lv_label_set_text(message, (confirm.config.message != NULL) ? confirm.config.message : "");
  lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(message, LV_PCT(100));
  lv_obj_set_flex_grow(message, 1);
  lv_obj_set_style_text_font(message, UI_FONT_CAPTION, 0);
  lv_obj_set_style_text_color(message, UI_COLOR_TEXT_DIM, 0);

  footer = lv_obj_create(dialog);
  lv_obj_remove_style_all(footer);
  lv_obj_set_size(footer, LV_PCT(100), 48);
  lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_gap(footer, UI_GAP_SM, 0);

  cancel_button = ui_button_create(footer, "CANCEL", UI_BUTTON_NEUTRAL, UI_FONT_BODY, NULL);
  lv_obj_set_flex_grow(cancel_button, 1);
  lv_obj_set_height(cancel_button, LV_PCT(100));
  lv_obj_add_event_cb(cancel_button, ui_confirm_cancel_event, LV_EVENT_CLICKED, NULL);

  accept_button = ui_button_create(footer,
                                   (confirm.config.confirm_text != NULL) ? confirm.config.confirm_text : "CONFIRM",
                                   confirm.config.destructive ? UI_BUTTON_DANGER : UI_BUTTON_SUCCESS,
                                   UI_FONT_BODY,
                                   NULL);
  lv_obj_set_flex_grow(accept_button, 1);
  lv_obj_set_height(accept_button, LV_PCT(100));
  lv_obj_add_event_cb(accept_button, ui_confirm_accept_event, LV_EVENT_CLICKED, NULL);

  confirm.open = true;
  return true;
}

bool ui_confirm_is_open(void)
{
  return confirm.open;
}

void ui_confirm_close(void)
{
  if (!confirm.open)
  {
    return;
  }

  confirm.open = false;
  if (confirm.overlay != NULL)
  {
    lv_obj_delete(confirm.overlay);
  }
  confirm.overlay = NULL;
}

static void ui_confirm_accept_event(lv_event_t *event)
{
  ui_confirm_cb_t callback = confirm.config.on_confirm;
  void *user_data = confirm.config.user_data;

  (void)event;

  ui_confirm_close();

  if (callback != NULL)
  {
    callback(user_data);
  }
}

static void ui_confirm_cancel_event(lv_event_t *event)
{
  (void)event;
  ui_confirm_close();
}
