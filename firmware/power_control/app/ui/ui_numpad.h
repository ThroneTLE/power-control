#ifndef UI_NUMPAD_H
#define UI_NUMPAD_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>

#include "lvgl.h"

/**
 * Called when the operator confirms an entry that passed range validation.
 * value_kv is already clamped to [min_kv, max_kv].
 */
typedef void (*ui_numpad_accept_cb_t)(float value_kv, void *user_data);

typedef struct
{
  const char *title;
  const char *unit;
  float initial_kv;
  float min_kv;
  float max_kv;
  uint8_t decimals;
  ui_numpad_accept_cb_t on_accept;
  void *user_data;
} ui_numpad_config_t;

/**
 * Open a modal numeric pad on the active screen. Only one instance can be
 * open at a time; a second call while one is open is ignored.
 * Returns true when the dialog was created.
 */
bool ui_numpad_open(const ui_numpad_config_t *config);

/**
 * True while the modal pad is on screen. Callers use this to suppress
 * automatic widget refreshes that would fight with operator input.
 */
bool ui_numpad_is_open(void);

/**
 * Close the pad without invoking the accept callback. Safe to call when
 * nothing is open.
 */
void ui_numpad_close(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_NUMPAD_H */
