#include "ads1220.h"

#include <string.h>

#include "cmsis_os2.h"

/* Register configuration written at init and verified by a read back:
 *   REG0 = 0x80: MUX = 1000b (single-ended AIN0 vs AVSS), gain x1, PGA on
 *   REG1 = 0xC4: 1000 SPS, normal mode, single-shot conversion (CM = 1)
 *   REG2 = 0x40: external reference on REFP0/REFN0
 *   REG3 = 0x00: IDACs off
 * The board feeds 0 V to 5 V voltage and current feedback into AIN0 and AIN1
 * respectively, with an external 5 V reference. */
static const uint8_t ads1220_config_registers[ADS1220_REGISTER_COUNT] = {
    ADS1220_REG0_MUX_AIN0_AVSS | ADS1220_REG0_GAIN_1 | 0U,
    ADS1220_REG1_DR_1000SPS | ADS1220_REG1_MODE_NORMAL | ADS1220_REG1_CM_SINGLE_SHOT,
    ADS1220_REG2_VREF_EXTERNAL,
    0x00U,
};

static ads1220_status_t ads1220_transfer(ads1220_handle_t *device,
                                         const uint8_t *tx,
                                         uint8_t *rx,
                                         size_t length);
static ads1220_status_t ads1220_write_registers(ads1220_handle_t *device,
                                                uint8_t start_register,
                                                const uint8_t *data,
                                                size_t count);
static ads1220_status_t ads1220_read_registers(ads1220_handle_t *device,
                                               uint8_t start_register,
                                               uint8_t *data,
                                               size_t count);
static ads1220_status_t ads1220_select_input(ads1220_handle_t *device, ads1220_input_t input);

ads1220_status_t ads1220_init(ads1220_handle_t *device, const ads1220_config_t *config)
{
  uint8_t readback[ADS1220_REGISTER_COUNT] = {0};
  ads1220_status_t status = ADS1220_STATUS_OK;
  static const uint8_t reset_command[] = {ADS1220_CMD_RESET};

  if (device == NULL || config == NULL || config->spi == NULL || config->cs_port == NULL)
  {
    return ADS1220_STATUS_ERROR_ARGUMENT;
  }

  memset(device, 0, sizeof(*device));
  device->spi = config->spi;
  device->cs_port = config->cs_port;
  device->cs_pin = config->cs_pin;
  device->timeout_ms = config->timeout_ms != 0U ? config->timeout_ms : ADS1220_DEFAULT_TIMEOUT_MS;
  device->vref_mv = config->vref_mv != 0U ? config->vref_mv : ADS1220_DEFAULT_VREF_MV;
  device->conversion_time_ms = config->conversion_time_ms != 0U
                                   ? config->conversion_time_ms
                                   : ADS1220_DEFAULT_CONVERSION_TIME_MS;
  device->selected_input = ADS1220_INPUT_AIN0;

  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_SET);

  /* RESET command, then wait 50 us + 32 x tCLK for the reset to complete. */
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_RESET);
  status = ads1220_transfer(device, reset_command, NULL, sizeof(reset_command));
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_SET);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }
  HAL_Delay(1);

  /* Write the four configuration registers in one WREG burst. */
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_RESET);
  status = ads1220_write_registers(device, 0U, ads1220_config_registers, ADS1220_REGISTER_COUNT);
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_SET);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  /* Read back and compare: a device that answers but misconfigures is worse
   * than one that never answers, because the loop would quietly scale wrong. */
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_RESET);
  status = ads1220_read_registers(device, 0U, readback, ADS1220_REGISTER_COUNT);
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_SET);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  if (memcmp(readback, ads1220_config_registers, ADS1220_REGISTER_COUNT) != 0)
  {
    return ADS1220_STATUS_ERROR_CONFIG;
  }

  device->initialized = true;
  return ADS1220_STATUS_OK;
}

/* Single-shot mode: START/SYNC kicks off one conversion, the device shuts
 * down when it is done. With no DRDY line wired, this is the only way to
 * know a fresh sample is waiting without guessing from the data rate. */
ads1220_status_t ads1220_start_conversion(ads1220_handle_t *device)
{
  static const uint8_t start_command[] = {ADS1220_CMD_START_SYNC};
  ads1220_status_t status = ADS1220_STATUS_OK;

  if (device == NULL || device->spi == NULL || !device->initialized)
  {
    return ADS1220_STATUS_ERROR_ARGUMENT;
  }

  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_RESET);
  status = ads1220_transfer(device, start_command, NULL, sizeof(start_command));
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_SET);

  return status;
}

ads1220_status_t ads1220_read_raw(ads1220_handle_t *device, int32_t *raw)
{
  /* RDATA command followed by 24 data clocks. The byte clocked out while the
   * command shifts in is the previous sample's MSB; bytes 1..3 are the data. */
  uint8_t tx[4] = {ADS1220_CMD_RDATA, 0x00U, 0x00U, 0x00U};
  uint8_t rx[4] = {0};
  uint32_t raw24 = 0U;
  ads1220_status_t status = ADS1220_STATUS_OK;

  if (device == NULL || device->spi == NULL || raw == NULL || !device->initialized)
  {
    return ADS1220_STATUS_ERROR_ARGUMENT;
  }

  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_RESET);
  status = ads1220_transfer(device, tx, rx, sizeof(tx));
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_SET);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  raw24 = ((uint32_t)rx[1] << 16U) | ((uint32_t)rx[2] << 8U) | (uint32_t)rx[3];
  *raw = (int32_t)((raw24 & 0x800000U) != 0U ? (raw24 | 0xFF000000U) : raw24);
  return ADS1220_STATUS_OK;
}

/* One full single-ended sample in millivolts: trigger, wait for the
 * conversion (1000 SPS -> 1 ms) and read the 24-bit result. */
ads1220_status_t ads1220_read_millivolts(ads1220_handle_t *device, int32_t *millivolts)
{
  return ads1220_read_input_millivolts(device, ADS1220_INPUT_AIN0, millivolts);
}

ads1220_status_t ads1220_read_input_millivolts(ads1220_handle_t *device,
                                               ads1220_input_t input,
                                               int32_t *millivolts)
{
  int32_t microvolts = 0;
  ads1220_status_t status = ADS1220_STATUS_OK;

  if (millivolts == NULL)
  {
    return ADS1220_STATUS_ERROR_ARGUMENT;
  }

  status = ads1220_read_input_microvolts(device, input, &microvolts);

  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  *millivolts = microvolts / 1000;
  return ADS1220_STATUS_OK;
}

ads1220_status_t ads1220_read_input_microvolts(ads1220_handle_t *device,
                                               ads1220_input_t input,
                                               int32_t *microvolts)
{
  int32_t raw = 0;
  ads1220_status_t status = ADS1220_STATUS_OK;

  if (device == NULL || microvolts == NULL)
  {
    return ADS1220_STATUS_ERROR_ARGUMENT;
  }

  status = ads1220_select_input(device, input);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  status = ads1220_start_conversion(device);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  osDelay(device->conversion_time_ms);

  status = ads1220_read_raw(device, &raw);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  *microvolts = ads1220_raw_to_microvolts(device, raw);
  return ADS1220_STATUS_OK;
}

static ads1220_status_t ads1220_select_input(ads1220_handle_t *device, ads1220_input_t input)
{
  uint8_t reg0 = ADS1220_REG0_GAIN_1;
  uint8_t readback = 0U;
  ads1220_status_t status = ADS1220_STATUS_OK;

  if (device == NULL || !device->initialized ||
      (input != ADS1220_INPUT_AIN0 && input != ADS1220_INPUT_AIN1))
  {
    return ADS1220_STATUS_ERROR_ARGUMENT;
  }

  if (device->selected_input == input)
  {
    return ADS1220_STATUS_OK;
  }

  reg0 |= (input == ADS1220_INPUT_AIN0) ? ADS1220_REG0_MUX_AIN0_AVSS
                                        : ADS1220_REG0_MUX_AIN1_AVSS;

  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_RESET);
  status = ads1220_write_registers(device, 0U, &reg0, 1U);
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_SET);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_RESET);
  status = ads1220_read_registers(device, 0U, &readback, 1U);
  HAL_GPIO_WritePin(device->cs_port, device->cs_pin, GPIO_PIN_SET);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  if ((readback & ADS1220_REG0_MUX_MASK) != (reg0 & ADS1220_REG0_MUX_MASK))
  {
    return ADS1220_STATUS_ERROR_CONFIG;
  }

  device->selected_input = input;
  return ADS1220_STATUS_OK;
}

int32_t ads1220_raw_to_millivolts(const ads1220_handle_t *device, int32_t raw)
{
  return ads1220_raw_to_microvolts(device, raw) / 1000;
}

int32_t ads1220_raw_to_microvolts(const ads1220_handle_t *device, int32_t raw)
{
  const uint16_t vref_mv = (device != NULL && device->vref_mv != 0U) ? device->vref_mv
                                                                      : ADS1220_DEFAULT_VREF_MV;
  const float microvolts = ((float)raw / ADS1220_ADC_FULL_SCALE) * ((float)vref_mv * 1000.0f);

  return (int32_t)(microvolts + ((microvolts >= 0.0f) ? 0.5f : -0.5f));
}

static ads1220_status_t ads1220_transfer(ads1220_handle_t *device,
                                         const uint8_t *tx,
                                         uint8_t *rx,
                                         size_t length)
{
  uint8_t dummy_tx[ADS1220_REGISTER_COUNT + 1U] = {0};
  uint8_t dummy_rx[ADS1220_REGISTER_COUNT + 1U] = {0};

  if (device == NULL || device->spi == NULL || length == 0U || length > (ADS1220_REGISTER_COUNT + 1U))
  {
    return ADS1220_STATUS_ERROR_ARGUMENT;
  }

  if (tx != NULL)
  {
    memcpy(dummy_tx, tx, length);
  }

  if (HAL_SPI_TransmitReceive(device->spi, dummy_tx, (rx != NULL) ? rx : dummy_rx, (uint16_t)length,
                              device->timeout_ms) != HAL_OK)
  {
    return ADS1220_STATUS_ERROR_SPI;
  }

  return ADS1220_STATUS_OK;
}

static ads1220_status_t ads1220_write_registers(ads1220_handle_t *device,
                                                uint8_t start_register,
                                                const uint8_t *data,
                                                size_t count)
{
  uint8_t tx[ADS1220_REGISTER_COUNT + 1U] = {0};

  if (data == NULL || count == 0U || count > ADS1220_REGISTER_COUNT || start_register >= ADS1220_REGISTER_COUNT)
  {
    return ADS1220_STATUS_ERROR_ARGUMENT;
  }

  tx[0] = (uint8_t)(ADS1220_CMD_WREG | ((uint16_t)start_register << 2U) | (uint16_t)(count - 1U));
  memcpy(&tx[1], data, count);
  return ads1220_transfer(device, tx, NULL, count + 1U);
}

static ads1220_status_t ads1220_read_registers(ads1220_handle_t *device,
                                               uint8_t start_register,
                                               uint8_t *data,
                                               size_t count)
{
  uint8_t tx[ADS1220_REGISTER_COUNT + 1U] = {0};
  uint8_t rx[ADS1220_REGISTER_COUNT + 1U] = {0};
  ads1220_status_t status = ADS1220_STATUS_OK;

  if (data == NULL || count == 0U || count > ADS1220_REGISTER_COUNT || start_register >= ADS1220_REGISTER_COUNT)
  {
    return ADS1220_STATUS_ERROR_ARGUMENT;
  }

  tx[0] = (uint8_t)(ADS1220_CMD_RREG | ((uint16_t)start_register << 2U) | (uint16_t)(count - 1U));
  status = ads1220_transfer(device, tx, rx, count + 1U);
  if (status != ADS1220_STATUS_OK)
  {
    return status;
  }

  memcpy(data, &rx[1], count);
  return ADS1220_STATUS_OK;
}
