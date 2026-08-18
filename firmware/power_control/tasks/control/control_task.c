#include "control_task.h"

#include "ad5693r.h"
#include "ads1220.h"
#include "control_context.h"
#include "cmsis_os2.h"
#include "feedback_filter.h"
#include "i2c.h"
#include "main.h"
#include "pid_controller.h"
#include "spi.h"

#define CONTROL_TASK_PERIOD_MS 10U
#define CONTROL_TASK_PERIOD_S  0.010f

#define CONTROL_REFERENCE_MIN_KV 0.0f
#define CONTROL_REFERENCE_MAX_KV 5.0f
#define CONTROL_DAC_MIN_VOLTS    0.0f
#define CONTROL_DAC_MAX_VOLTS    5.0f
#define CONTROL_ADC_MAX_KV       5.0f
#define CONTROL_ADC_MAX_MA       3.0f

/* AD5693R: 16-bit DAC, 0 V to 5 V span configured at init. */
#define CONTROL_ADC_VREF_MV          5000U
#define CONTROL_ADC_CONVERSION_MS    2U
#define CONTROL_ADC_RECOVERY_MS      500U
#define CONTROL_ADC_RECOVERABLE_FAULTS (CONTROL_FAULT_ADC_INIT | CONTROL_FAULT_ADC_IO)

#define CONTROL_PID_KP 0.5f
#define CONTROL_PID_KI 0.4f
#define CONTROL_PID_KD 0.0f
#define CONTROL_PID_INTEGRAL_LIMIT (CONTROL_DAC_MAX_VOLTS / CONTROL_PID_KI)
#define CONTROL_PID_CORRECTION_MIN_VOLTS (-CONTROL_DAC_MAX_VOLTS)
#define CONTROL_PID_CORRECTION_MAX_VOLTS CONTROL_DAC_MAX_VOLTS
#define CONTROL_SETPOINT_RATE_LIMIT 10.0f
#define CONTROL_OUTPUT_RATE_LIMIT   10.0f
#define CONTROL_PID_ERROR_DEADBAND_KV 0.0f
#define CONTROL_PID_INTEGRAL_ACTIVE_BAND_KV 0.010f
#define CONTROL_VOLTAGE_HOLD_ENTER_KV 0.0005f
#define CONTROL_VOLTAGE_HOLD_RELEASE_KV 0.001f
#define CONTROL_VOLTAGE_HOLD_CONFIRM_SAMPLES 10U
#define CONTROL_FEEDBACK_FILTER_SLOW_ALPHA 0.03125f
#define CONTROL_FEEDBACK_FILTER_FAST_ALPHA 0.25f
#define CONTROL_VOLTAGE_FILTER_FAST_THRESHOLD_KV 0.002f
#define CONTROL_CURRENT_FILTER_FAST_THRESHOLD_MA 0.010f

static bool control_task_init_dac(ad5693r_handle_t *ad5693r);
static bool control_task_init_adc(ads1220_handle_t *ads1220);
static bool control_task_init_pid(pid_controller_t *pid);
static bool control_task_read_feedback(ads1220_handle_t *ads1220,
                                       feedback_filter_t *voltage_filter,
                                       feedback_filter_t *current_filter,
                                       float *feedback_kv,
                                       float *feedback_ma);
static void control_task_set_power_enabled(bool enabled);
static bool control_task_is_constant_current_mode(void);
static float control_task_reference_to_feedforward_volts(float reference_kv);
static uint16_t control_task_volts_to_raw(float volts);
static float control_task_microvolts_to_feedback_kv(int32_t microvolts);
static float control_task_microvolts_to_feedback_ma(int32_t microvolts);
static float control_task_abs(float value);
static float control_task_clamp(float value, float min_value, float max_value);

void start_control_task(void *argument)
{
  control_task_entry(argument);
}

void control_task_entry(void *argument)
{
  ad5693r_handle_t ad5693r = {0};
  ads1220_handle_t ads1220 = {0};
  pid_controller_t pid = {0};
  feedback_filter_t voltage_filter = {0};
  feedback_filter_t current_filter = {0};
  uint32_t fault_flags = CONTROL_FAULT_NONE;
  float feedback_kv = 0.0f;
  float feedback_ma = 0.0f;
  float dac_volts = 0.0f;
  bool constant_current_mode = false;
  bool voltage_hold_active = false;
  float voltage_hold_reference_kv = 0.0f;
  uint8_t voltage_hold_confirm_count = 0U;
  uint16_t dac_raw = 0U;
  bool loop_was_enabled = false;
  uint32_t last_adc_recovery_ms = 0U;
  uint32_t adc_error_count = 0U;
  uint32_t adc_recovery_count = 0U;

  (void)argument;

  control_task_set_power_enabled(false);

  if (!control_context_init())
  {
    fault_flags |= CONTROL_FAULT_CONTEXT;
  }

  if (!control_task_init_pid(&pid))
  {
    fault_flags |= CONTROL_FAULT_PID;
  }
  feedback_filter_init(&voltage_filter,
                       CONTROL_FEEDBACK_FILTER_SLOW_ALPHA,
                       CONTROL_FEEDBACK_FILTER_FAST_ALPHA,
                       CONTROL_VOLTAGE_FILTER_FAST_THRESHOLD_KV,
                       0.0f);
  feedback_filter_init(&current_filter,
                       CONTROL_FEEDBACK_FILTER_SLOW_ALPHA,
                       CONTROL_FEEDBACK_FILTER_FAST_ALPHA,
                       CONTROL_CURRENT_FILTER_FAST_THRESHOLD_MA,
                       0.0f);

  if (!control_task_init_dac(&ad5693r))
  {
    fault_flags |= CONTROL_FAULT_DAC_INIT;
  }

  if (!control_task_init_adc(&ads1220))
  {
    fault_flags |= CONTROL_FAULT_ADC_INIT;
    ++adc_error_count;
  }

  /* Start in standby: the output stays off until the operator confirms it on
   * the panel, so a reset never re-energises the load on its own. */
  control_set_loop_enabled(false);
  constant_current_mode = control_task_is_constant_current_mode();
  control_update_snapshot(feedback_kv,
                          feedback_ma,
                          dac_volts,
                          constant_current_mode,
                          adc_error_count,
                          adc_recovery_count,
                          fault_flags);

  for (;;)
  {
    const uint32_t now_ms = (uint32_t)osKernelGetTickCount();
    bool loop_enabled = false;

    constant_current_mode = control_task_is_constant_current_mode();

    if ((fault_flags & CONTROL_ADC_RECOVERABLE_FAULTS) != 0U &&
        (now_ms - last_adc_recovery_ms) >= CONTROL_ADC_RECOVERY_MS)
    {
      last_adc_recovery_ms = now_ms;
      fault_flags &= ~CONTROL_ADC_RECOVERABLE_FAULTS;

      if (!control_task_init_adc(&ads1220))
      {
        fault_flags |= CONTROL_FAULT_ADC_INIT;
      }
      else
      {
        feedback_filter_reset(&voltage_filter, feedback_kv);
        feedback_filter_reset(&current_filter, feedback_ma);
        if (!control_task_read_feedback(&ads1220,
                                        &voltage_filter,
                                        &current_filter,
                                        &feedback_kv,
                                        &feedback_ma))
        {
          fault_flags |= CONTROL_FAULT_ADC_IO;
          ads1220.initialized = false;
        }
        else
        {
          ++adc_recovery_count;
        }
      }
    }

    loop_enabled = (fault_flags == CONTROL_FAULT_NONE) && control_get_loop_enabled();

    /* Restart the ramp from the present measurement whenever the output is
     * re-enabled, so leaving standby does not step the DAC with stale state. */
    if (loop_enabled && !loop_was_enabled)
    {
      pid_controller_reset(&pid, 0.0f, feedback_kv, feedback_kv);
      voltage_hold_active = false;
      voltage_hold_confirm_count = 0U;
    }
    loop_was_enabled = loop_enabled;

    if (loop_enabled)
    {
      const float reference_kv =
          control_task_clamp(control_get_reference_kv(), CONTROL_REFERENCE_MIN_KV, CONTROL_REFERENCE_MAX_KV);

      if (control_task_read_feedback(&ads1220,
                                     &voltage_filter,
                                     &current_filter,
                                     &feedback_kv,
                                     &feedback_ma))
      {
        const float voltage_error_kv = reference_kv - feedback_kv;

        if (voltage_hold_active &&
            (control_task_abs(reference_kv - voltage_hold_reference_kv) > CONTROL_VOLTAGE_HOLD_ENTER_KV ||
             control_task_abs(voltage_error_kv) > CONTROL_VOLTAGE_HOLD_RELEASE_KV))
        {
          voltage_hold_active = false;
          voltage_hold_confirm_count = 0U;
        }

        if (!voltage_hold_active)
        {
          const float correction_volts =
              pid_controller_update(&pid, reference_kv, feedback_kv, CONTROL_TASK_PERIOD_S);
          const pid_controller_state_t pid_state = pid_controller_get_state(&pid);
          const float feedforward_volts = control_task_reference_to_feedforward_volts(pid_state.active_setpoint);
          const float requested_dac_volts = feedforward_volts + correction_volts;
          dac_volts = control_task_clamp(requested_dac_volts, CONTROL_DAC_MIN_VOLTS, CONTROL_DAC_MAX_VOLTS);
          if (dac_volts != requested_dac_volts)
          {
            pid_controller_track_output(&pid, dac_volts - feedforward_volts);
          }

          if ((pid_state.flags & PID_CONTROLLER_FLAG_SETPOINT_RATE_LIMITED) == 0U &&
              control_task_abs(voltage_error_kv) <= CONTROL_VOLTAGE_HOLD_ENTER_KV)
          {
            if (voltage_hold_confirm_count < CONTROL_VOLTAGE_HOLD_CONFIRM_SAMPLES)
            {
              ++voltage_hold_confirm_count;
            }

            if (voltage_hold_confirm_count >= CONTROL_VOLTAGE_HOLD_CONFIRM_SAMPLES)
            {
              voltage_hold_active = true;
              voltage_hold_reference_kv = reference_kv;
            }
          }
          else
          {
            voltage_hold_confirm_count = 0U;
          }
        }
        dac_raw = control_task_volts_to_raw(dac_volts);

        if (ad5693r_write_dac(&ad5693r, dac_raw) != AD5693R_STATUS_OK)
        {
          fault_flags |= CONTROL_FAULT_DAC_IO;
          control_set_loop_enabled(false);
          control_task_set_power_enabled(false);
        }
        else
        {
          /* Only energise after both feedback channels and the requested DAC
           * value have completed successfully. */
          control_task_set_power_enabled(true);
        }
      }
      else
      {
        fault_flags |= CONTROL_FAULT_ADC_IO;
        ++adc_error_count;
        ads1220.initialized = false;
        last_adc_recovery_ms = now_ms;
        control_set_loop_enabled(false);
        control_task_set_power_enabled(false);
      }
    }
    else
    {
      control_task_set_power_enabled(false);
      voltage_hold_active = false;
      voltage_hold_confirm_count = 0U;
      dac_volts = CONTROL_DAC_MIN_VOLTS;
      if (ad5693r.address_7bit != 0U)
      {
        (void)ad5693r_write_dac(&ad5693r, 0U);
      }

      /* Keep both feedback channels live in standby. A transfer failure starts
       * the same bounded recovery sequence used while running, but recovery
       * never restores loop_enabled or energises the output automatically. */
      if ((fault_flags & CONTROL_ADC_RECOVERABLE_FAULTS) == 0U && ads1220.initialized &&
          !control_task_read_feedback(&ads1220,
                                      &voltage_filter,
                                      &current_filter,
                                      &feedback_kv,
                                      &feedback_ma))
      {
        fault_flags |= CONTROL_FAULT_ADC_IO;
        ++adc_error_count;
        ads1220.initialized = false;
        last_adc_recovery_ms = now_ms;
      }
    }

    control_update_snapshot(feedback_kv,
                            feedback_ma,
                            dac_volts,
                            constant_current_mode,
                            adc_error_count,
                            adc_recovery_count,
                            fault_flags);
    osDelay(CONTROL_TASK_PERIOD_MS);
  }
}

static bool control_task_init_dac(ad5693r_handle_t *ad5693r)
{
  const ad5693r_config_t config = {
      .i2c = &hi2c1,
      .timeout_ms = AD5693R_DEFAULT_TIMEOUT_MS,
  };

  if (ad5693r_init(ad5693r, &config) != AD5693R_STATUS_OK)
  {
    return false;
  }

  return ad5693r_write_dac(ad5693r, 0U) == AD5693R_STATUS_OK;
}

static bool control_task_init_adc(ads1220_handle_t *ads1220)
{
  const ads1220_config_t config = {
      .spi = &hspi2,
      .cs_port = ADS1220_CS_GPIO_Port,
      .cs_pin = ADS1220_CS_Pin,
      .timeout_ms = ADS1220_DEFAULT_TIMEOUT_MS,
      .vref_mv = CONTROL_ADC_VREF_MV,
      .conversion_time_ms = CONTROL_ADC_CONVERSION_MS,
  };

  return ads1220_init(ads1220, &config) == ADS1220_STATUS_OK;
}

static bool control_task_init_pid(pid_controller_t *pid)
{
  const pid_controller_config_t config = {
      .kp = CONTROL_PID_KP,
      .ki = CONTROL_PID_KI,
      .kd = CONTROL_PID_KD,
      .output_min = CONTROL_PID_CORRECTION_MIN_VOLTS,
      .output_max = CONTROL_PID_CORRECTION_MAX_VOLTS,
      .integral_min = -CONTROL_PID_INTEGRAL_LIMIT,
      .integral_max = CONTROL_PID_INTEGRAL_LIMIT,
      .setpoint_rate_limit = CONTROL_SETPOINT_RATE_LIMIT,
      .output_rate_limit = CONTROL_OUTPUT_RATE_LIMIT,
      .derivative_filter_tau = 0.0f,
      .error_deadband = CONTROL_PID_ERROR_DEADBAND_KV,
      .integral_active_band = CONTROL_PID_INTEGRAL_ACTIVE_BAND_KV,
  };

  if (!pid_controller_init(pid, &config))
  {
    return false;
  }

  pid_controller_reset(pid, 0.0f, 0.0f, 0.0f);
  return true;
}

static bool control_task_read_feedback(ads1220_handle_t *ads1220,
                                       feedback_filter_t *voltage_filter,
                                       feedback_filter_t *current_filter,
                                       float *feedback_kv,
                                       float *feedback_ma)
{
  int32_t voltage_uv = 0;
  int32_t current_uv = 0;
  float raw_feedback_kv = 0.0f;
  float raw_feedback_ma = 0.0f;

  if (ads1220 == NULL || voltage_filter == NULL || current_filter == NULL ||
      feedback_kv == NULL || feedback_ma == NULL)
  {
    return false;
  }

  if (ads1220_read_input_microvolts(ads1220, ADS1220_INPUT_AIN0, &voltage_uv) != ADS1220_STATUS_OK ||
      ads1220_read_input_microvolts(ads1220, ADS1220_INPUT_AIN1, &current_uv) != ADS1220_STATUS_OK)
  {
    return false;
  }

  raw_feedback_kv = control_task_microvolts_to_feedback_kv(voltage_uv);
  raw_feedback_ma = control_task_microvolts_to_feedback_ma(current_uv);
  *feedback_kv = feedback_filter_update(voltage_filter, raw_feedback_kv);
  *feedback_ma = feedback_filter_update(current_filter, raw_feedback_ma);
  return true;
}

static void control_task_set_power_enabled(bool enabled)
{
  HAL_GPIO_WritePin(POWER_EN_GPIO_Port, POWER_EN_Pin, enabled ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

static bool control_task_is_constant_current_mode(void)
{
  return HAL_GPIO_ReadPin(CV_CC_STATUS_GPIO_Port, CV_CC_STATUS_Pin) == GPIO_PIN_RESET;
}

static float control_task_reference_to_feedforward_volts(float reference_kv)
{
  const float clamped_reference =
      control_task_clamp(reference_kv, CONTROL_REFERENCE_MIN_KV, CONTROL_REFERENCE_MAX_KV);

  return (clamped_reference / CONTROL_REFERENCE_MAX_KV) * CONTROL_DAC_MAX_VOLTS;
}

static uint16_t control_task_volts_to_raw(float volts)
{
  const float clamped = control_task_clamp(volts, CONTROL_DAC_MIN_VOLTS, CONTROL_DAC_MAX_VOLTS);
  return (uint16_t)(((clamped * (float)AD5693R_DAC_RAW_MAX) / CONTROL_DAC_MAX_VOLTS) + 0.5f);
}

static float control_task_microvolts_to_feedback_kv(int32_t microvolts)
{
  const float volts = (float)microvolts / 1000000.0f;
  return control_task_clamp((volts / CONTROL_DAC_MAX_VOLTS) * CONTROL_ADC_MAX_KV,
                            CONTROL_REFERENCE_MIN_KV,
                            CONTROL_REFERENCE_MAX_KV);
}

static float control_task_microvolts_to_feedback_ma(int32_t microvolts)
{
  const float volts = (float)microvolts / 1000000.0f;
  return control_task_clamp((volts / CONTROL_DAC_MAX_VOLTS) * CONTROL_ADC_MAX_MA,
                            0.0f,
                            CONTROL_ADC_MAX_MA);
}

static float control_task_abs(float value)
{
  return (value >= 0.0f) ? value : -value;
}

static float control_task_clamp(float value, float min_value, float max_value)
{
  if (value < min_value)
  {
    return min_value;
  }

  if (value > max_value)
  {
    return max_value;
  }

  return value;
}
