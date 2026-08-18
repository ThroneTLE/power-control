#ifndef ADS1220_H
#define ADS1220_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

#include "stm32h7xx_hal.h"

/* SPI commands, 8-bit (ADS1220 datasheet, Table 8-7). The interface is SPI
 * mode 1 (CPOL = 0, CPHA = 1) with a maximum SCLK of 4.096 MHz. */
#define ADS1220_CMD_RESET       0x06U
#define ADS1220_CMD_START_SYNC  0x08U
#define ADS1220_CMD_POWERDOWN   0x02U
#define ADS1220_CMD_RDATA       0x10U
#define ADS1220_CMD_RREG        0x20U /* OR with (reg << 2) | (count - 1) */
#define ADS1220_CMD_WREG        0x40U /* OR with (reg << 2) | (count - 1) */

/* Configuration register bit fields; all four registers reset to 0x00. */
#define ADS1220_REG0_MUX_AIN0_AVSS  (8U << 4) /* single-ended AIN0 vs AVSS */
#define ADS1220_REG0_MUX_AIN1_AVSS  (9U << 4) /* single-ended AIN1 vs AVSS */
#define ADS1220_REG0_MUX_MASK        (0x0FU << 4)
#define ADS1220_REG0_GAIN_1         (0U << 1)
#define ADS1220_REG1_DR_1000SPS     (6U << 5)
#define ADS1220_REG1_MODE_NORMAL    (0U << 3)
#define ADS1220_REG1_CM_SINGLE_SHOT (1U << 2) /* 1 = single-shot, 0 = continuous */
#define ADS1220_REG2_VREF_EXTERNAL  (1U << 6) /* REFP0/REFN0, not the 2.048 V internal ref */

#define ADS1220_REGISTER_COUNT      4U
#define ADS1220_ADC_FULL_SCALE      8388608.0f /* 2^23 */

#define ADS1220_DEFAULT_TIMEOUT_MS      20U
#define ADS1220_DEFAULT_VREF_MV         5000U
#define ADS1220_DEFAULT_CONVERSION_TIME_MS 2U

typedef enum
{
  ADS1220_STATUS_OK = 0,
  ADS1220_STATUS_ERROR_ARGUMENT,
  ADS1220_STATUS_ERROR_SPI,
  ADS1220_STATUS_ERROR_CONFIG
} ads1220_status_t;

typedef enum
{
  ADS1220_INPUT_AIN0 = 0,
  ADS1220_INPUT_AIN1
} ads1220_input_t;

typedef struct
{
  SPI_HandleTypeDef *spi;
  GPIO_TypeDef *cs_port;
  uint16_t cs_pin;
  uint32_t timeout_ms;
  uint16_t vref_mv;            /* external reference voltage */
  uint16_t conversion_time_ms; /* single-shot conversion wait */
} ads1220_config_t;

typedef struct
{
  SPI_HandleTypeDef *spi;
  GPIO_TypeDef *cs_port;
  uint16_t cs_pin;
  uint32_t timeout_ms;
  uint16_t vref_mv;
  uint16_t conversion_time_ms;
  ads1220_input_t selected_input;
  bool initialized;
} ads1220_handle_t;

ads1220_status_t ads1220_init(ads1220_handle_t *device, const ads1220_config_t *config);
ads1220_status_t ads1220_start_conversion(ads1220_handle_t *device);
ads1220_status_t ads1220_read_raw(ads1220_handle_t *device, int32_t *raw);
ads1220_status_t ads1220_read_millivolts(ads1220_handle_t *device, int32_t *millivolts);
ads1220_status_t ads1220_read_input_millivolts(ads1220_handle_t *device,
                                               ads1220_input_t input,
                                               int32_t *millivolts);
ads1220_status_t ads1220_read_input_microvolts(ads1220_handle_t *device,
                                               ads1220_input_t input,
                                               int32_t *microvolts);
int32_t ads1220_raw_to_millivolts(const ads1220_handle_t *device, int32_t raw);
int32_t ads1220_raw_to_microvolts(const ads1220_handle_t *device, int32_t raw);

#ifdef __cplusplus
}
#endif

#endif /* ADS1220_H */
