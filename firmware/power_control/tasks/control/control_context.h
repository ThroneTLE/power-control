#ifndef CONTROL_CONTEXT_H
#define CONTROL_CONTEXT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

#include "pid_settings.h"

typedef enum
{
  CONTROL_PID_STATE_DEFAULTS = 0,
  CONTROL_PID_STATE_SAVED,
  CONTROL_PID_STATE_RAM_ONLY,
  CONTROL_PID_STATE_PENDING_APPLY,
  CONTROL_PID_STATE_PENDING_SAVE,
  CONTROL_PID_STATE_FLASH_ERROR,
  CONTROL_PID_STATE_APPLY_ERROR
} control_pid_state_t;

typedef enum
{
  CONTROL_PID_REQUEST_ACCEPTED = 0,
  CONTROL_PID_REQUEST_INVALID,
  CONTROL_PID_REQUEST_OUTPUT_ACTIVE,
  CONTROL_PID_REQUEST_BUSY
} control_pid_request_result_t;

typedef struct
{
  float reference_kv;
  float feedback_kv;
  float feedback_ma;
  float dac_volts;
  bool loop_enabled;
  bool constant_current_mode;
  uint32_t adc_error_count;
  uint32_t adc_recovery_count;
  uint32_t fault_flags;
  pid_settings_t pid_settings;
  uint32_t pid_settings_revision;
  control_pid_state_t pid_state;
} control_snapshot_t;

enum
{
  CONTROL_FAULT_NONE = 0U,
  CONTROL_FAULT_CONTEXT = 1U << 0U,
  CONTROL_FAULT_ADC_INIT = 1U << 1U,
  CONTROL_FAULT_DAC_INIT = 1U << 2U,
  CONTROL_FAULT_ADC_IO = 1U << 3U,
  CONTROL_FAULT_DAC_IO = 1U << 4U,
  CONTROL_FAULT_PID = 1U << 5U
};

bool control_context_init(void);
void control_set_reference_kv(float kv);
float control_get_reference_kv(void);
void control_set_loop_enabled(bool enabled);
bool control_get_loop_enabled(void);
bool control_get_pid_settings(pid_settings_t *settings, uint32_t *revision);
control_pid_request_result_t control_request_pid_settings(const pid_settings_t *settings, bool persist);
bool control_take_pid_settings_request(pid_settings_t *settings, bool *persist);
void control_complete_pid_settings_request(bool applied, bool saved);
void control_update_snapshot(float feedback_kv,
                             float feedback_ma,
                             float dac_volts,
                             bool constant_current_mode,
                             uint32_t adc_error_count,
                             uint32_t adc_recovery_count,
                             uint32_t fault_flags);
bool control_get_snapshot(control_snapshot_t *snapshot);

#ifdef __cplusplus
}
#endif

#endif /* CONTROL_CONTEXT_H */
