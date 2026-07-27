#ifndef UI_SCREEN_MAIN_H
#define UI_SCREEN_MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "control_context.h"
#include "lvgl.h"

/**
 * Build the whole operator interface (header, alarm banner, tab pages) on the
 * active screen of the given display. Call once, after ui_theme_init().
 */
void ui_screen_main_create(lv_display_t *display);

/**
 * Push a fresh control snapshot into the widgets. Safe to call at any rate;
 * widgets that the operator is currently manipulating are left alone.
 */
void ui_screen_main_update(const control_snapshot_t *snapshot);

/**
 * Refresh the diagnostics page counters (touch controller state, LVGL heap).
 * Separated from the control update because it runs at a slower cadence.
 */
void ui_screen_main_update_diagnostics(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_SCREEN_MAIN_H */
