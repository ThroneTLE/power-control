#include "ad5693r.h"

#include <string.h>

static ad5693r_status_t ad5693r_write_frame(ad5693r_handle_t *device,
                                            uint8_t command,
                                            uint16_t value);
static uint16_t ad5693r_hal_address(const ad5693r_handle_t *device);

ad5693r_status_t ad5693r_init(ad5693r_handle_t *device, const ad5693r_config_t *config)
{
  ad5693r_status_t status = AD5693R_STATUS_OK;

  if (device == NULL || config == NULL || config->i2c == NULL)
  {
    return AD5693R_STATUS_ERROR_ARGUMENT;
  }

  memset(device, 0, sizeof(*device));
  device->i2c = config->i2c;
  device->timeout_ms = config->timeout_ms != 0U ? config->timeout_ms : AD5693R_DEFAULT_TIMEOUT_MS;

  status = ad5693r_probe(device);
  if (status != AD5693R_STATUS_OK)
  {
    return status;
  }

  /* The device can reset its I2C state before the software-reset transaction
   * completes, which HAL reports as an acknowledge failure. Confirm recovery
   * with a fresh address probe instead of treating that transaction as the
   * authoritative result. */
  (void)ad5693r_write_control(device, AD5693R_CONTROL_RESET);
  HAL_Delay(AD5693R_RESET_RECOVERY_MS);

  status = ad5693r_probe(device);
  if (status != AD5693R_STATUS_OK)
  {
    return status;
  }

  /* Configure the 0 V to 5 V output span: gain x2 on the internal 2.5 V
   * reference, which is enabled by default. */
  status = ad5693r_write_control(device, AD5693R_CONTROL_SPAN_5V);
  if (status != AD5693R_STATUS_OK)
  {
    return status;
  }

  /* Power-on reset already outputs zero scale, but write it explicitly so the
   * cached raw value is meaningful before the first loop update. */
  return ad5693r_write_dac(device, 0U);
}

ad5693r_status_t ad5693r_probe(ad5693r_handle_t *device)
{
  static const uint8_t addresses[] = {AD5693R_I2C_ADDRESS_A0_LOW, AD5693R_I2C_ADDRESS_A0_HIGH};

  if (device == NULL || device->i2c == NULL)
  {
    return AD5693R_STATUS_ERROR_ARGUMENT;
  }

  for (size_t i = 0U; i < (sizeof(addresses) / sizeof(addresses[0])); ++i)
  {
    device->address_7bit = addresses[i];
    if (HAL_I2C_IsDeviceReady(device->i2c, ad5693r_hal_address(device), 2U, device->timeout_ms) == HAL_OK)
    {
      return AD5693R_STATUS_OK;
    }
  }

  device->address_7bit = 0U;
  return AD5693R_STATUS_ERROR_NOT_FOUND;
}

ad5693r_status_t ad5693r_write_dac(ad5693r_handle_t *device, uint16_t raw)
{
  ad5693r_status_t status = AD5693R_STATUS_OK;

  if (device == NULL)
  {
    return AD5693R_STATUS_ERROR_ARGUMENT;
  }

  raw = (raw > AD5693R_DAC_RAW_MAX) ? AD5693R_DAC_RAW_MAX : raw;
  status = ad5693r_write_frame(device, AD5693R_CMD_WRITE_DAC, raw);
  if (status == AD5693R_STATUS_OK)
  {
    device->dac_raw = raw;
  }

  return status;
}

ad5693r_status_t ad5693r_write_control(ad5693r_handle_t *device, uint16_t value)
{
  return ad5693r_write_frame(device, AD5693R_CMD_WRITE_CONTROL, value);
}

ad5693r_status_t ad5693r_read_input(ad5693r_handle_t *device, uint16_t *value)
{
  uint8_t data[2] = {0};

  if (device == NULL || device->i2c == NULL || value == NULL || device->address_7bit == 0U)
  {
    return AD5693R_STATUS_ERROR_ARGUMENT;
  }

  /* The read back operation needs no command byte: an address byte with R/W=1
   * is enough for the device to transmit the input register contents. */
  if (HAL_I2C_Master_Receive(device->i2c, ad5693r_hal_address(device), data, sizeof(data), device->timeout_ms) != HAL_OK)
  {
    return AD5693R_STATUS_ERROR_I2C;
  }

  *value = (uint16_t)(((uint16_t)data[0] << 8U) | data[1]);
  return AD5693R_STATUS_OK;
}

uint16_t ad5693r_raw_to_millivolts(uint16_t raw)
{
  const uint32_t scaled = ((uint32_t)raw * AD5693R_OUTPUT_SPAN_MV) + (AD5693R_DAC_RAW_MAX / 2U);

  return (uint16_t)(scaled / AD5693R_DAC_RAW_MAX);
}

static ad5693r_status_t ad5693r_write_frame(ad5693r_handle_t *device,
                                            uint8_t command,
                                            uint16_t value)
{
  uint8_t data[3] = {command, (uint8_t)(value >> 8U), (uint8_t)(value & 0x00FFU)};

  if (device == NULL || device->i2c == NULL || device->address_7bit == 0U)
  {
    return AD5693R_STATUS_ERROR_ARGUMENT;
  }

  if (HAL_I2C_Master_Transmit(device->i2c, ad5693r_hal_address(device), data, sizeof(data), device->timeout_ms) != HAL_OK)
  {
    return AD5693R_STATUS_ERROR_I2C;
  }

  return AD5693R_STATUS_OK;
}

static uint16_t ad5693r_hal_address(const ad5693r_handle_t *device)
{
  return (uint16_t)((uint16_t)device->address_7bit << 1U);
}
