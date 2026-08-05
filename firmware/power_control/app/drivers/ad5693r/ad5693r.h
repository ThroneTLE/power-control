#ifndef AD5693R_H
#define AD5693R_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

#include "stm32h7xx_hal.h"

/* 7-bit I2C addresses: the five MSBs are 10011, bit 1 follows the A0 pin and
 * the LSB is 0 (AD5693R datasheet, Table 11). */
#define AD5693R_I2C_ADDRESS_A0_LOW   0x4CU
#define AD5693R_I2C_ADDRESS_A0_HIGH  0x4EU
#define AD5693R_DEFAULT_TIMEOUT_MS   20U
#define AD5693R_DAC_RAW_MAX          65535U
#define AD5693R_OUTPUT_SPAN_MV       5000U /* 2.5 V internal reference, gain x2 */

/* Command byte, DB7:DB4 selects the operation; DB3:DB0 are don't care
 * (AD5693R datasheet, Table 12). */
#define AD5693R_CMD_WRITE_INPUT      0x00U
#define AD5693R_CMD_UPDATE_DAC       0x10U /* software LDAC */
#define AD5693R_CMD_WRITE_DAC        0x20U /* updates the output directly */
#define AD5693R_CMD_WRITE_CONTROL    0x30U
#define AD5693R_CMD_READ_CONTROL     0x40U
#define AD5693R_CMD_READ_DAC         0x50U

/* Control register bits in the 16-bit data word (AD5693R datasheet, Table 13). */
#define AD5693R_CONTROL_RESET        (1U << 15)
#define AD5693R_CONTROL_PD1          (1U << 14)
#define AD5693R_CONTROL_PD0          (1U << 13)
#define AD5693R_CONTROL_REF_DISABLE  (1U << 12)
#define AD5693R_CONTROL_GAIN_2       (1U << 11)

/* Normal operation, internal 2.5 V reference on, gain x2: 0 V to 5 V span. */
#define AD5693R_CONTROL_SPAN_5V      0x0800U

typedef enum
{
  AD5693R_STATUS_OK = 0,
  AD5693R_STATUS_ERROR_ARGUMENT,
  AD5693R_STATUS_ERROR_NOT_FOUND,
  AD5693R_STATUS_ERROR_I2C
} ad5693r_status_t;

typedef struct
{
  I2C_HandleTypeDef *i2c;
  uint32_t timeout_ms;
} ad5693r_config_t;

typedef struct
{
  I2C_HandleTypeDef *i2c;
  uint32_t timeout_ms;
  uint16_t address_7bit;
  uint16_t dac_raw;
} ad5693r_handle_t;

ad5693r_status_t ad5693r_init(ad5693r_handle_t *device, const ad5693r_config_t *config);
ad5693r_status_t ad5693r_probe(ad5693r_handle_t *device);
ad5693r_status_t ad5693r_write_dac(ad5693r_handle_t *device, uint16_t raw);
ad5693r_status_t ad5693r_write_control(ad5693r_handle_t *device, uint16_t value);
ad5693r_status_t ad5693r_read_input(ad5693r_handle_t *device, uint16_t *value);
uint16_t ad5693r_raw_to_millivolts(uint16_t raw);

#ifdef __cplusplus
}
#endif

#endif /* AD5693R_H */
