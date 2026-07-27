#include "ui_theme.h"

static lv_style_t style_card;
static lv_style_t style_caption;
static lv_style_t style_button;
static lv_style_t style_button_pressed;
static bool styles_ready = false;

static void ui_theme_build_styles(void);
static lv_color_t ui_button_variant_color(ui_button_variant_t variant);

void ui_theme_init(lv_display_t *display)
{
  lv_theme_t *theme = NULL;
  lv_obj_t *screen = NULL;

  if (display == NULL)
  {
    return;
  }

  theme = lv_theme_default_init(display, UI_COLOR_PRIMARY, UI_COLOR_FEEDBACK, true, UI_FONT_BODY);
  if (theme != NULL)
  {
    lv_display_set_theme(display, theme);
  }

  ui_theme_build_styles();

  screen = lv_display_get_screen_active(display);
  if (screen != NULL)
  {
    lv_obj_set_style_bg_color(screen, UI_COLOR_BG, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 0, 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  }
}

lv_obj_t *ui_card_create(lv_obj_t *parent)
{
  lv_obj_t *card = lv_obj_create(parent);

  ui_theme_build_styles();
  lv_obj_add_style(card, &style_card, 0);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);

  return card;
}

lv_obj_t *ui_caption_create(lv_obj_t *parent, const char *text)
{
  lv_obj_t *label = lv_label_create(parent);

  ui_theme_build_styles();
  lv_obj_add_style(label, &style_caption, 0);
  lv_label_set_text(label, (text != NULL) ? text : "");

  return label;
}

lv_obj_t *ui_button_create(lv_obj_t *parent,
                           const char *text,
                           ui_button_variant_t variant,
                           const lv_font_t *font,
                           lv_obj_t **label_out)
{
  lv_obj_t *button = lv_button_create(parent);
  lv_obj_t *label = NULL;

  ui_theme_build_styles();
  lv_obj_add_style(button, &style_button, 0);
  lv_obj_add_style(button, &style_button_pressed, LV_STATE_PRESSED);
  ui_button_set_variant(button, variant);

  label = lv_label_create(button);
  lv_label_set_text(label, (text != NULL) ? text : "");
  lv_obj_set_style_text_font(label, (font != NULL) ? font : UI_FONT_BODY, 0);
  lv_obj_set_style_text_color(label, UI_COLOR_TEXT, 0);
  lv_obj_center(label);

  if (label_out != NULL)
  {
    *label_out = label;
  }

  return button;
}

void ui_button_set_variant(lv_obj_t *button, ui_button_variant_t variant)
{
  if (button == NULL)
  {
    return;
  }

  lv_obj_set_style_bg_color(button, ui_button_variant_color(variant), 0);
  lv_obj_set_style_border_color(button,
                               (variant == UI_BUTTON_NEUTRAL) ? UI_COLOR_BORDER
                                                              : ui_button_variant_color(variant),
                               0);
}

static void ui_theme_build_styles(void)
{
  if (styles_ready)
  {
    return;
  }
  styles_ready = true;

  lv_style_init(&style_card);
  lv_style_set_bg_color(&style_card, UI_COLOR_SURFACE);
  lv_style_set_bg_opa(&style_card, LV_OPA_COVER);
  lv_style_set_border_color(&style_card, UI_COLOR_BORDER);
  lv_style_set_border_width(&style_card, 1);
  lv_style_set_radius(&style_card, 8);
  lv_style_set_pad_all(&style_card, UI_GAP_MD);
  lv_style_set_pad_gap(&style_card, UI_GAP_SM);
  lv_style_set_text_color(&style_card, UI_COLOR_TEXT);

  lv_style_init(&style_caption);
  lv_style_set_text_font(&style_caption, UI_FONT_CAPTION);
  lv_style_set_text_color(&style_caption, UI_COLOR_TEXT_DIM);
  lv_style_set_text_letter_space(&style_caption, 1);

  lv_style_init(&style_button);
  lv_style_set_radius(&style_button, 6);
  lv_style_set_border_width(&style_button, 1);
  lv_style_set_bg_opa(&style_button, LV_OPA_COVER);
  lv_style_set_min_height(&style_button, 44);
  lv_style_set_pad_hor(&style_button, UI_GAP_MD);
  lv_style_set_shadow_width(&style_button, 0);

  lv_style_init(&style_button_pressed);
  lv_style_set_bg_opa(&style_button_pressed, LV_OPA_80);
  lv_style_set_translate_y(&style_button_pressed, 1);
}

static lv_color_t ui_button_variant_color(ui_button_variant_t variant)
{
  switch (variant)
  {
    case UI_BUTTON_PRIMARY:
      return UI_COLOR_PRIMARY;
    case UI_BUTTON_SUCCESS:
      return UI_COLOR_RUN;
    case UI_BUTTON_DANGER:
      return UI_COLOR_FAULT;
    case UI_BUTTON_NEUTRAL:
    default:
      return UI_COLOR_SURFACE_ALT;
  }
}
