#include "lcd_task.h"

#include "cmsis_os2.h"
#include "control_context.h"
#include "lcd_display.h"
#include "lvgl.h"
#include "touch_lvgl.h"
#include "ui_screen_main.h"
#include "ui_theme.h"

#include <stdbool.h>
#include <stdint.h>

#define LCD_TASK_PERIOD_MS   2U
#define LCD_TASK_IDLE_MS     20U
#define TOUCH_INIT_DELAY_MS  500U
#define TOUCH_INIT_RETRY_MS  500U
#define UI_CONTROL_PERIOD_MS 100U
#define UI_DIAG_PERIOD_MS    500U

/* LVGL reads time through this callback instead of us accumulating a fixed
 * increment per loop. Rendering a frame can take much longer than the loop
 * period, and a fixed increment makes LVGL's clock drift behind real time,
 * which is what makes scroll animations look uneven. The RTOS tick is 1 kHz,
 * so it maps to milliseconds directly. */
static uint32_t lcd_task_tick_get(void)
{
  return (uint32_t)osKernelGetTickCount();
}

void start_lcd_task(void *argument)
{
  lcd_task_entry(argument);
}

void lcd_task_entry(void *argument)
{
  lv_display_t *display = NULL;
  control_snapshot_t snapshot = {0};
  bool touch_initialized = false;
  uint32_t elapsed_ms = 0U;
  uint32_t last_touch_init_attempt_ms = 0U;
  uint32_t last_control_update_ms = 0U;
  uint32_t last_diag_update_ms = 0U;

  (void)argument;

  lv_init();
  lv_tick_set_cb(lcd_task_tick_get);
  lcd_display_reset();
  lcd_display_clear(0x0000U);
  display = lcd_display_lvgl_init();
  if (display == NULL)
  {
    for (;;)
    {
      osDelay(1000);
    }
  }

  ui_theme_init(display);
  ui_screen_main_create(display);
  lv_refr_now(display);
  lcd_display_backlight_on();

  for (;;)
  {
    uint32_t next_due_ms = lv_timer_handler();

    elapsed_ms = (uint32_t)osKernelGetTickCount();

    if (!touch_initialized && elapsed_ms >= TOUCH_INIT_DELAY_MS &&
        (elapsed_ms - last_touch_init_attempt_ms) >= TOUCH_INIT_RETRY_MS)
    {
      touch_initialized = touch_lvgl_init(display);
      last_touch_init_attempt_ms = elapsed_ms;
    }

    /* Widget updates are deferred while an animation is running: rebuilding
     * label text mid-scroll invalidates areas that then have to be redrawn on
     * top of the animation, which is the main source of visible stutter. */
    if (lv_anim_count_running() == 0)
    {
      if ((elapsed_ms - last_control_update_ms) >= UI_CONTROL_PERIOD_MS)
      {
        if (control_get_snapshot(&snapshot))
        {
          ui_screen_main_update(&snapshot);
        }
        last_control_update_ms = elapsed_ms;
      }

      if ((elapsed_ms - last_diag_update_ms) >= UI_DIAG_PERIOD_MS)
      {
        ui_screen_main_update_diagnostics();
        last_diag_update_ms = elapsed_ms;
      }
    }

    /* Honour LVGL's own estimate of when it next needs servicing, clamped so we
     * always yield to the control task and never sleep through an animation
     * frame. Sleeping a fixed period regardless of render time is what made the
     * effective frame rate uneven. */
    if (next_due_ms == LV_NO_TIMER_READY || next_due_ms > LCD_TASK_IDLE_MS)
    {
      next_due_ms = LCD_TASK_IDLE_MS;
    }
    if (next_due_ms < LCD_TASK_PERIOD_MS)
    {
      next_due_ms = LCD_TASK_PERIOD_MS;
    }

    osDelay(next_due_ms);
  }
}
