#include "ui_numpad.h"

#include "ui_theme.h"

#include <string.h>

#define UI_NUMPAD_BUFFER_LEN 12U
#define UI_NUMPAD_WIDTH      420
#define UI_NUMPAD_HEIGHT     420

typedef struct
{
  lv_obj_t *overlay;
  lv_obj_t *entry_label;
  lv_obj_t *hint_label;
  lv_obj_t *accept_button;
  char buffer[UI_NUMPAD_BUFFER_LEN];
  ui_numpad_config_t config;
  bool open;
} ui_numpad_t;

static ui_numpad_t numpad;

static const char *const numpad_map[] = {
    "7", "8", "9", "\n",
    "4", "5", "6", "\n",
    "1", "2", "3", "\n",
    ".", "0", LV_SYMBOL_BACKSPACE, "",
};

static void ui_numpad_matrix_event(lv_event_t *event);
static void ui_numpad_accept_event(lv_event_t *event);
static void ui_numpad_cancel_event(lv_event_t *event);
static void ui_numpad_append(const char *token);
static void ui_numpad_backspace(void);
static void ui_numpad_refresh(void);
static bool ui_numpad_parse(float *value_out);
static void ui_numpad_format_initial(void);
static int32_t ui_numpad_decimal_scale(void);

bool ui_numpad_open(const ui_numpad_config_t *config)
{
  lv_obj_t *dialog = NULL;
  lv_obj_t *title = NULL;
  lv_obj_t *matrix = NULL;
  lv_obj_t *footer = NULL;
  lv_obj_t *cancel_button = NULL;

  if (config == NULL || numpad.open)
  {
    return false;
  }

  memset(&numpad, 0, sizeof(numpad));
  numpad.config = *config;
  ui_numpad_format_initial();

  numpad.overlay = lv_obj_create(lv_screen_active());
  lv_obj_remove_style_all(numpad.overlay);
  lv_obj_set_size(numpad.overlay, UI_SCREEN_WIDTH, UI_SCREEN_HEIGHT);
  /* The screen is a flex column; opt out so the overlay covers everything
   * instead of being placed as another flex item. */
  lv_obj_add_flag(numpad.overlay, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_pos(numpad.overlay, 0, 0);
  lv_obj_set_style_bg_color(numpad.overlay, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(numpad.overlay, LV_OPA_70, 0);
  lv_obj_add_flag(numpad.overlay, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(numpad.overlay, LV_OBJ_FLAG_SCROLLABLE);

  dialog = ui_card_create(numpad.overlay);
  lv_obj_set_size(dialog, UI_NUMPAD_WIDTH, UI_NUMPAD_HEIGHT);
  lv_obj_center(dialog);
  lv_obj_set_flex_flow(dialog, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(dialog, UI_GAP_MD, 0);
  lv_obj_set_style_pad_row(dialog, UI_GAP_SM, 0);

  title = lv_label_create(dialog);
  lv_label_set_text(title, (numpad.config.title != NULL) ? numpad.config.title : "Enter value");
  lv_obj_set_style_text_font(title, UI_FONT_H2, 0);
  lv_obj_set_style_text_color(title, UI_COLOR_TEXT, 0);

  numpad.entry_label = lv_label_create(dialog);
  lv_obj_set_width(numpad.entry_label, LV_PCT(100));
  lv_obj_set_style_text_font(numpad.entry_label, UI_FONT_VALUE, 0);
  lv_obj_set_style_text_color(numpad.entry_label, UI_COLOR_TEXT, 0);
  lv_obj_set_style_text_align(numpad.entry_label, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_set_style_bg_color(numpad.entry_label, UI_COLOR_SURFACE_ALT, 0);
  lv_obj_set_style_bg_opa(numpad.entry_label, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(numpad.entry_label, 6, 0);
  lv_obj_set_style_pad_all(numpad.entry_label, UI_GAP_SM, 0);

  numpad.hint_label = lv_label_create(dialog);
  lv_obj_set_style_text_font(numpad.hint_label, UI_FONT_MICRO, 0);
  lv_obj_set_style_text_color(numpad.hint_label, UI_COLOR_TEXT_DIM, 0);

  matrix = lv_buttonmatrix_create(dialog);
  lv_buttonmatrix_set_map(matrix, numpad_map);
  lv_obj_set_width(matrix, LV_PCT(100));
  lv_obj_set_flex_grow(matrix, 1);
  lv_obj_set_style_bg_opa(matrix, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(matrix, 0, 0);
  lv_obj_set_style_pad_all(matrix, 0, 0);
  lv_obj_set_style_pad_gap(matrix, UI_GAP_XS, 0);
  lv_obj_set_style_text_font(matrix, UI_FONT_H1, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(matrix, UI_COLOR_SURFACE_ALT, LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(matrix, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_radius(matrix, 6, LV_PART_ITEMS);
  lv_obj_add_event_cb(matrix, ui_numpad_matrix_event, LV_EVENT_VALUE_CHANGED, NULL);

  footer = lv_obj_create(dialog);
  lv_obj_remove_style_all(footer);
  lv_obj_set_size(footer, LV_PCT(100), 48);
  lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_gap(footer, UI_GAP_SM, 0);

  cancel_button = ui_button_create(footer, "CANCEL", UI_BUTTON_NEUTRAL, UI_FONT_BODY, NULL);
  lv_obj_set_flex_grow(cancel_button, 1);
  lv_obj_set_height(cancel_button, LV_PCT(100));
  lv_obj_add_event_cb(cancel_button, ui_numpad_cancel_event, LV_EVENT_CLICKED, NULL);

  numpad.accept_button = ui_button_create(footer, "SET", UI_BUTTON_PRIMARY, UI_FONT_BODY, NULL);
  lv_obj_set_flex_grow(numpad.accept_button, 1);
  lv_obj_set_height(numpad.accept_button, LV_PCT(100));
  lv_obj_add_event_cb(numpad.accept_button, ui_numpad_accept_event, LV_EVENT_CLICKED, NULL);

  numpad.open = true;
  ui_numpad_refresh();

  return true;
}

bool ui_numpad_is_open(void)
{
  return numpad.open;
}

void ui_numpad_close(void)
{
  if (!numpad.open)
  {
    return;
  }

  numpad.open = false;
  if (numpad.overlay != NULL)
  {
    lv_obj_delete(numpad.overlay);
  }
  numpad.overlay = NULL;
  numpad.entry_label = NULL;
  numpad.hint_label = NULL;
  numpad.accept_button = NULL;
}

static void ui_numpad_matrix_event(lv_event_t *event)
{
  lv_obj_t *matrix = (lv_obj_t *)lv_event_get_target(event);
  const char *token = NULL;

  if (matrix == NULL)
  {
    return;
  }

  token = lv_buttonmatrix_get_button_text(matrix, lv_buttonmatrix_get_selected_button(matrix));
  if (token == NULL)
  {
    return;
  }

  if (strcmp(token, LV_SYMBOL_BACKSPACE) == 0)
  {
    ui_numpad_backspace();
  }
  else
  {
    ui_numpad_append(token);
  }

  ui_numpad_refresh();
}

static void ui_numpad_accept_event(lv_event_t *event)
{
  ui_numpad_accept_cb_t callback = numpad.config.on_accept;
  void *user_data = numpad.config.user_data;
  float value = 0.0f;

  (void)event;

  if (!ui_numpad_parse(&value))
  {
    return;
  }

  ui_numpad_close();

  if (callback != NULL)
  {
    callback(value, user_data);
  }
}

static void ui_numpad_cancel_event(lv_event_t *event)
{
  (void)event;
  ui_numpad_close();
}

static void ui_numpad_append(const char *token)
{
  const size_t length = strlen(numpad.buffer);

  if (length + 1U >= UI_NUMPAD_BUFFER_LEN)
  {
    return;
  }

  if (strcmp(token, ".") == 0)
  {
    if (strchr(numpad.buffer, '.') != NULL || numpad.config.decimals == 0U)
    {
      return;
    }
    if (length == 0U)
    {
      numpad.buffer[0] = '0';
      numpad.buffer[1] = '.';
      numpad.buffer[2] = '\0';
      return;
    }
  }
  else
  {
    const char *dot = strchr(numpad.buffer, '.');
    if (dot != NULL && strlen(dot + 1) >= numpad.config.decimals)
    {
      return;
    }
  }

  numpad.buffer[length] = token[0];
  numpad.buffer[length + 1U] = '\0';
}

static void ui_numpad_backspace(void)
{
  const size_t length = strlen(numpad.buffer);

  if (length > 0U)
  {
    numpad.buffer[length - 1U] = '\0';
  }
}

static void ui_numpad_refresh(void)
{
  float value = 0.0f;
  const bool valid = ui_numpad_parse(&value);
  const char *unit = (numpad.config.unit != NULL) ? numpad.config.unit : "";
  const int32_t decimal_scale = ui_numpad_decimal_scale();
  const int32_t min_scaled = (int32_t)((numpad.config.min_kv * (float)decimal_scale) + 0.5f);
  const int32_t max_scaled = (int32_t)((numpad.config.max_kv * (float)decimal_scale) + 0.5f);

  if (numpad.entry_label != NULL)
  {
    lv_label_set_text_fmt(numpad.entry_label,
                          "%s %s",
                          (numpad.buffer[0] != '\0') ? numpad.buffer : "0",
                          unit);
    lv_obj_set_style_text_color(numpad.entry_label, valid ? UI_COLOR_TEXT : UI_COLOR_WARN, 0);
  }

  if (numpad.hint_label != NULL)
  {
    if (numpad.config.decimals == 0U)
    {
      lv_label_set_text_fmt(numpad.hint_label,
                            "Range %ld - %ld %s",
                            (long)min_scaled,
                            (long)max_scaled,
                            unit);
    }
    else
    {
      lv_label_set_text_fmt(numpad.hint_label,
                            "Range %ld.%0*ld - %ld.%0*ld %s",
                            (long)(min_scaled / decimal_scale),
                            (int)numpad.config.decimals,
                            (long)(min_scaled % decimal_scale),
                            (long)(max_scaled / decimal_scale),
                            (int)numpad.config.decimals,
                            (long)(max_scaled % decimal_scale),
                            unit);
    }
  }

  if (numpad.accept_button != NULL)
  {
    if (valid)
    {
      lv_obj_remove_state(numpad.accept_button, LV_STATE_DISABLED);
    }
    else
    {
      lv_obj_add_state(numpad.accept_button, LV_STATE_DISABLED);
    }
  }
}

static bool ui_numpad_parse(float *value_out)
{
  float integer_part = 0.0f;
  float fraction = 0.0f;
  float scale = 0.1f;
  bool seen_dot = false;
  bool seen_digit = false;

  if (numpad.buffer[0] == '\0')
  {
    return false;
  }

  for (const char *cursor = numpad.buffer; *cursor != '\0'; ++cursor)
  {
    if (*cursor == '.')
    {
      seen_dot = true;
      continue;
    }

    if (*cursor < '0' || *cursor > '9')
    {
      return false;
    }

    seen_digit = true;
    if (seen_dot)
    {
      fraction += (float)(*cursor - '0') * scale;
      scale *= 0.1f;
    }
    else
    {
      integer_part = (integer_part * 10.0f) + (float)(*cursor - '0');
    }
  }

  if (!seen_digit)
  {
    return false;
  }

  const float value = integer_part + fraction;
  if (value < numpad.config.min_kv || value > numpad.config.max_kv)
  {
    return false;
  }

  if (value_out != NULL)
  {
    *value_out = value;
  }

  return true;
}

static void ui_numpad_format_initial(void)
{
  const int32_t decimal_scale = ui_numpad_decimal_scale();
  const int32_t scaled = (int32_t)((numpad.config.initial_kv * (float)decimal_scale) + 0.5f);

  if (scaled <= 0)
  {
    numpad.buffer[0] = '\0';
    return;
  }

  if (numpad.config.decimals == 0U)
  {
    lv_snprintf(numpad.buffer, sizeof(numpad.buffer), "%ld", (long)scaled);
  }
  else
  {
    lv_snprintf(numpad.buffer,
                sizeof(numpad.buffer),
                "%ld.%0*ld",
                (long)(scaled / decimal_scale),
                (int)numpad.config.decimals,
                (long)(scaled % decimal_scale));
  }
}

static int32_t ui_numpad_decimal_scale(void)
{
  int32_t scale = 1;

  for (uint8_t index = 0U; index < numpad.config.decimals; ++index)
  {
    scale *= 10;
  }

  return scale;
}
