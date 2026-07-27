#include "lcd_display.h"

#include "cmsis_os2.h"
#include "ltdc.h"
#include "main.h"

#define LCD_FRAMEBUFFER_0_ADDRESS LCD_FRAMEBUFFER_ADDRESS

/* One frame is 975 x 527 pixel clocks at 33 MHz, so ~15.6 ms. Waiting much
 * longer than two frames means the reload interrupt is never going to arrive. */
#define LCD_RELOAD_TIMEOUT_MS 40U

static uint16_t lcd_back_buffer[LCD_DISPLAY_WIDTH * LCD_DISPLAY_HEIGHT] __attribute__((section(".sdram"), aligned(32)));

/* Set by the LTDC reload interrupt, polled by the LCD task. Only ever written in
 * the ISR and read in the task, so a plain volatile flag is enough; no
 * read-modify-write happens on either side. */
static volatile bool lcd_reload_pending = false;
static lv_display_t *lcd_display = NULL;

static void lcd_display_swap_buffers(uint8_t *px_map);
static void lcd_display_flush(lv_display_t *display, const lv_area_t *area, uint8_t *px_map);
static void lcd_display_flush_wait(lv_display_t *display);

void lcd_display_reset(void)
{
  HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET);
  HAL_Delay(20);
  HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET);
  HAL_Delay(120);
}

void lcd_display_backlight_on(void)
{
  HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, GPIO_PIN_SET);
}

void lcd_display_backlight_off(void)
{
  HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin, GPIO_PIN_RESET);
}

void lcd_display_clear(uint16_t color)
{
  uint16_t *framebuffer = (uint16_t *)LCD_FRAMEBUFFER_ADDRESS;

  for (uint32_t i = 0; i < LCD_DISPLAY_WIDTH * LCD_DISPLAY_HEIGHT; ++i)
  {
    framebuffer[i] = color;
    lcd_back_buffer[i] = color;
  }
}

lv_display_t *lcd_display_lvgl_init(void)
{
  lv_display_t *display = lv_display_create((int32_t)LCD_DISPLAY_WIDTH, (int32_t)LCD_DISPLAY_HEIGHT);
  if (display == NULL)
  {
    return NULL;
  }

  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(display, lcd_display_flush);

  /* Without a wait callback LVGL busy-spins on `while(disp->flushing);` whenever
   * it needs the other buffer back. Ours blocks on the RTOS instead, so the
   * control task runs during the vertical blanking wait. */
  lv_display_set_flush_wait_cb(display, lcd_display_flush_wait);

  /* DIRECT, not FULL. In DIRECT mode LVGL redraws only the invalidated area,
   * then repairs the other buffer on the next frame in refr_sync_areas(). That
   * repair looks expensive, but lv_area_diff() first subtracts the current
   * frame's invalid area from the pending sync areas: during a steady scroll
   * the same region is invalidated every frame, so the sync list empties and no
   * copy happens at all. FULL mode would instead redraw all 800x480 for every
   * single label change, which is far worse when the panel is sitting idle. */
  lv_display_set_buffers(display,
                         (void *)LCD_FRAMEBUFFER_0_ADDRESS,
                         lcd_back_buffer,
                         LCD_FRAMEBUFFER_SIZE,
                         LV_DISPLAY_RENDER_MODE_DIRECT);

  lcd_display = display;
  return display;
}

/* Point the LTDC at the freshly rendered buffer and arm the swap for the next
 * vertical blanking. This returns immediately: the swap has been requested, not
 * completed, and lcd_display_flush_ready_from_isr() reports it as done once the
 * reload interrupt fires. Swapping mid-frame would tear, hence VBR rather than
 * an immediate reload. */
static void lcd_display_swap_buffers(uint8_t *px_map)
{
  lcd_reload_pending = true;

  (void)HAL_LTDC_SetAddress_NoReload(&hltdc, (uint32_t)px_map, 0U);

  /* Enables LTDC_IT_RR internally, so the reload event will reach our callback. */
  (void)HAL_LTDC_Reload(&hltdc, LTDC_RELOAD_VERTICAL_BLANKING);
}

static void lcd_display_flush(lv_display_t *display, const lv_area_t *area, uint8_t *px_map)
{
  (void)area;

  if (lv_display_flush_is_last(display))
  {
    /* Do not call lv_display_flush_ready() here: the new buffer is not on screen
     * until the reload lands. Leaving disp->flushing set is what lets LVGL know
     * it must wait before drawing into the buffer the LTDC is still scanning. */
    lcd_display_swap_buffers(px_map);
    return;
  }

  lv_display_flush_ready(display);
}

/* Called by LVGL when it needs the pending flush to finish. Sleeping in 1 ms
 * steps costs at most one tick of latency against a 15.6 ms frame, and unlike
 * the old spin it lets the control task run. */
static void lcd_display_flush_wait(lv_display_t *display)
{
  const uint32_t start_ms = HAL_GetTick();
  const bool scheduler_running = (osKernelGetState() == osKernelRunning);

  /* Compare an elapsed difference, not two absolute ticks: the subtraction stays
   * correct across the 32-bit tick wrap, where `now < deadline` would time out
   * immediately and drop a frame. */
  while (lcd_reload_pending && (HAL_GetTick() - start_ms) < LCD_RELOAD_TIMEOUT_MS)
  {
    if (scheduler_running)
    {
      osDelay(1U);
    }
    /* Before osKernelStart() there is no scheduler to yield to, so the first
     * frame drawn by lv_refr_now() at init has to spin. HAL_GetTick() still
     * advances because the timebase is TIM4, not SysTick. */
  }

  /* On timeout give up rather than wedge the UI: the frame is lost but the task
   * keeps running, and a stuck reload shows up as a frozen panel we can debug
   * instead of a hard hang inside the render loop. */
  lcd_reload_pending = false;
  (void)display;
}

/* LTDC register-reload interrupt. HAL_LTDC_IRQHandler() has already cleared the
 * flag and disabled LTDC_IT_RR by the time we get here, so the swap the flush
 * requested is now live on the panel. */
void HAL_LTDC_ReloadEventCallback(LTDC_HandleTypeDef *hltdc_handle)
{
  if (hltdc_handle->Instance != LTDC)
  {
    return;
  }

  lcd_reload_pending = false;

  if (lcd_display != NULL)
  {
    /* lv_display_flush_ready() only clears a flag, which is safe from an ISR;
     * it carries LV_ATTRIBUTE_FLUSH_READY for exactly this use. */
    lv_display_flush_ready(lcd_display);
  }
}
