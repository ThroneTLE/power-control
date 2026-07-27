#ifndef UI_CONFIRM_H
#define UI_CONFIRM_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>

#include "lvgl.h"

typedef void (*ui_confirm_cb_t)(void *user_data);

typedef struct
{
  const char *title;
  const char *message;
  const char *confirm_text;
  bool destructive;
  ui_confirm_cb_t on_confirm;
  void *user_data;
} ui_confirm_config_t;

/**
 * Open a modal yes/no dialog. Only one instance can be open at a time.
 * on_confirm runs after the dialog is torn down, so callbacks may open
 * another dialog safely.
 */
bool ui_confirm_open(const ui_confirm_config_t *config);

/**
 * True while the dialog is on screen.
 */
bool ui_confirm_is_open(void);

/**
 * Dismiss the dialog without invoking on_confirm.
 */
void ui_confirm_close(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_CONFIRM_H */
