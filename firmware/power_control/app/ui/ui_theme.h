#ifndef UI_THEME_H
#define UI_THEME_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"

/* Screen geometry ---------------------------------------------------------- */
#define UI_SCREEN_WIDTH   800
#define UI_SCREEN_HEIGHT  480
#define UI_HEADER_HEIGHT  52
#define UI_BANNER_HEIGHT  40
#define UI_TABBAR_HEIGHT  46

/* Spacing scale ----------------------------------------------------------- */
#define UI_GAP_XS 4
#define UI_GAP_SM 8
#define UI_GAP_MD 12
#define UI_GAP_LG 16

/* Palette (dark industrial) ----------------------------------------------- */
#define UI_HEX_BG          0x0E1116
#define UI_HEX_SURFACE     0x171D26
#define UI_HEX_SURFACE_ALT 0x212936
#define UI_HEX_BORDER      0x303B4B
#define UI_HEX_TEXT        0xE6EDF3
#define UI_HEX_TEXT_DIM    0x8C9AAA
#define UI_HEX_PRIMARY     0x3B82F6
#define UI_HEX_RUN         0x22C55E
#define UI_HEX_IDLE        0x64748B
#define UI_HEX_WARN        0xF59E0B
#define UI_HEX_FAULT       0xEF4444
#define UI_HEX_SETPOINT    0xF59E0B
#define UI_HEX_FEEDBACK    0x38BDF8

#define UI_COLOR_BG          lv_color_hex(UI_HEX_BG)
#define UI_COLOR_SURFACE     lv_color_hex(UI_HEX_SURFACE)
#define UI_COLOR_SURFACE_ALT lv_color_hex(UI_HEX_SURFACE_ALT)
#define UI_COLOR_BORDER      lv_color_hex(UI_HEX_BORDER)
#define UI_COLOR_TEXT        lv_color_hex(UI_HEX_TEXT)
#define UI_COLOR_TEXT_DIM    lv_color_hex(UI_HEX_TEXT_DIM)
#define UI_COLOR_PRIMARY     lv_color_hex(UI_HEX_PRIMARY)
#define UI_COLOR_RUN         lv_color_hex(UI_HEX_RUN)
#define UI_COLOR_IDLE        lv_color_hex(UI_HEX_IDLE)
#define UI_COLOR_WARN        lv_color_hex(UI_HEX_WARN)
#define UI_COLOR_FAULT       lv_color_hex(UI_HEX_FAULT)
#define UI_COLOR_SETPOINT    lv_color_hex(UI_HEX_SETPOINT)
#define UI_COLOR_FEEDBACK    lv_color_hex(UI_HEX_FEEDBACK)

/* Type ramp --------------------------------------------------------------- */
#define UI_FONT_READOUT  (&lv_font_montserrat_48)
#define UI_FONT_VALUE    (&lv_font_montserrat_26)
#define UI_FONT_H1       (&lv_font_montserrat_22)
#define UI_FONT_H2       (&lv_font_montserrat_18)
#define UI_FONT_BODY     (&lv_font_montserrat_16)
#define UI_FONT_CAPTION  (&lv_font_montserrat_14)
#define UI_FONT_MICRO    (&lv_font_montserrat_12)

/**
 * Install the dark theme on the display and build the shared styles.
 * Must be called once after lv_display_create() and before any widget is made.
 */
void ui_theme_init(lv_display_t *display);

/**
 * Turn a bare lv_obj into a padded panel with border and rounded corners.
 */
lv_obj_t *ui_card_create(lv_obj_t *parent);

/**
 * Small uppercase caption used as a field label above a value.
 */
lv_obj_t *ui_caption_create(lv_obj_t *parent, const char *text);

typedef enum
{
  UI_BUTTON_PRIMARY = 0,
  UI_BUTTON_NEUTRAL,
  UI_BUTTON_SUCCESS,
  UI_BUTTON_DANGER
} ui_button_variant_t;

/**
 * Touch-target sized button (>= 44 px tall) carrying a centred label.
 * The label is returned through label_out when it is not NULL.
 */
lv_obj_t *ui_button_create(lv_obj_t *parent,
                           const char *text,
                           ui_button_variant_t variant,
                           const lv_font_t *font,
                           lv_obj_t **label_out);

/**
 * Recolour an existing button in place, e.g. when a control changes meaning.
 */
void ui_button_set_variant(lv_obj_t *button, ui_button_variant_t variant);

#ifdef __cplusplus
}
#endif

#endif /* UI_THEME_H */
