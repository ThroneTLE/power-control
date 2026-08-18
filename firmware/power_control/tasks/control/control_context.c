#include "control_context.h"

#include "cmsis_os2.h"

#define CONTROL_REFERENCE_MIN_KV 0.0f
#define CONTROL_REFERENCE_MAX_KV 5.0f

static float g_reference_kv = 0.0f;
static control_snapshot_t g_snapshot = {0};
static osMutexId_t g_context_mutex = NULL;
static pid_settings_t g_pid_settings = {0};
static pid_settings_t g_pending_pid_settings = {0};
static uint32_t g_pid_settings_revision = 0U;
static bool g_pid_request_pending = false;
static bool g_pid_request_in_progress = false;
static bool g_pid_request_persist = false;

static float control_clamp_reference(float kv);
static void control_lock(void);
static void control_unlock(void);

bool control_context_init(void)
{
  uint32_t pid_sequence = 0U;
  const bool pid_loaded = pid_settings_load(&g_pid_settings, &pid_sequence);

  if (!pid_loaded)
  {
    pid_settings_set_defaults(&g_pid_settings);
  }

  if (g_context_mutex == NULL)
  {
    static const osMutexAttr_t context_mutex_attributes = {
        .name = "control_context",
    };
    g_context_mutex = osMutexNew(&context_mutex_attributes);
  }

  control_lock();
  g_reference_kv = CONTROL_REFERENCE_MIN_KV;
  g_snapshot.reference_kv = g_reference_kv;
  g_snapshot.feedback_kv = 0.0f;
  g_snapshot.feedback_ma = 0.0f;
  g_snapshot.dac_volts = 0.0f;
  g_snapshot.loop_enabled = false;
  g_snapshot.constant_current_mode = false;
  g_snapshot.adc_error_count = 0U;
  g_snapshot.adc_recovery_count = 0U;
  g_snapshot.fault_flags = (g_context_mutex == NULL) ? CONTROL_FAULT_CONTEXT : CONTROL_FAULT_NONE;
  g_pid_settings_revision = pid_loaded ? pid_sequence : 0U;
  g_snapshot.pid_settings = g_pid_settings;
  g_snapshot.pid_settings_revision = g_pid_settings_revision;
  g_snapshot.pid_state = pid_loaded ? CONTROL_PID_STATE_SAVED : CONTROL_PID_STATE_DEFAULTS;
  g_pid_request_pending = false;
  g_pid_request_in_progress = false;
  g_pid_request_persist = false;
  control_unlock();

  return g_context_mutex != NULL;
}

void control_set_reference_kv(float kv)
{
  control_lock();
  g_reference_kv = control_clamp_reference(kv);
  g_snapshot.reference_kv = g_reference_kv;
  control_unlock();
}

float control_get_reference_kv(void)
{
  float kv = 0.0f;
  control_lock();
  kv = g_reference_kv;
  control_unlock();
  return kv;
}

void control_set_loop_enabled(bool enabled)
{
  control_lock();
  if (!enabled || (!g_pid_request_pending && !g_pid_request_in_progress))
  {
    g_snapshot.loop_enabled = enabled;
  }
  control_unlock();
}

bool control_get_loop_enabled(void)
{
  bool enabled = false;
  control_lock();
  enabled = g_snapshot.loop_enabled;
  control_unlock();
  return enabled;
}

bool control_get_pid_settings(pid_settings_t *settings, uint32_t *revision)
{
  if (settings == NULL)
  {
    return false;
  }

  control_lock();
  *settings = g_pid_settings;
  if (revision != NULL)
  {
    *revision = g_pid_settings_revision;
  }
  control_unlock();
  return true;
}

control_pid_request_result_t control_request_pid_settings(const pid_settings_t *settings, bool persist)
{
  control_pid_request_result_t result = CONTROL_PID_REQUEST_ACCEPTED;

  if (!pid_settings_is_valid(settings))
  {
    return CONTROL_PID_REQUEST_INVALID;
  }

  control_lock();
  if (g_snapshot.loop_enabled)
  {
    result = CONTROL_PID_REQUEST_OUTPUT_ACTIVE;
  }
  else if (g_pid_request_pending || g_pid_request_in_progress)
  {
    result = CONTROL_PID_REQUEST_BUSY;
  }
  else
  {
    g_pending_pid_settings = *settings;
    g_pid_request_persist = persist;
    g_pid_request_pending = true;
    g_snapshot.pid_state = persist ? CONTROL_PID_STATE_PENDING_SAVE : CONTROL_PID_STATE_PENDING_APPLY;
  }
  control_unlock();
  return result;
}

bool control_take_pid_settings_request(pid_settings_t *settings, bool *persist)
{
  bool available = false;

  if (settings == NULL || persist == NULL)
  {
    return false;
  }

  control_lock();
  if (g_pid_request_pending && !g_pid_request_in_progress)
  {
    *settings = g_pending_pid_settings;
    *persist = g_pid_request_persist;
    g_pid_request_pending = false;
    g_pid_request_in_progress = true;
    available = true;
  }
  control_unlock();
  return available;
}

void control_complete_pid_settings_request(bool applied, bool saved)
{
  control_lock();
  if (g_pid_request_in_progress)
  {
    if (!applied)
    {
      g_snapshot.pid_state = CONTROL_PID_STATE_APPLY_ERROR;
    }
    else
    {
      g_pid_settings = g_pending_pid_settings;
      ++g_pid_settings_revision;
      g_snapshot.pid_settings = g_pid_settings;
      g_snapshot.pid_settings_revision = g_pid_settings_revision;
      g_snapshot.pid_state = g_pid_request_persist
                                 ? (saved ? CONTROL_PID_STATE_SAVED : CONTROL_PID_STATE_FLASH_ERROR)
                                 : CONTROL_PID_STATE_RAM_ONLY;
    }

    g_pid_request_in_progress = false;
    g_pid_request_persist = false;
  }
  control_unlock();
}

void control_update_snapshot(float feedback_kv,
                             float feedback_ma,
                             float dac_volts,
                             bool constant_current_mode,
                             uint32_t adc_error_count,
                             uint32_t adc_recovery_count,
                             uint32_t fault_flags)
{
  control_lock();
  g_snapshot.reference_kv = g_reference_kv;
  g_snapshot.feedback_kv = feedback_kv;
  g_snapshot.feedback_ma = feedback_ma;
  g_snapshot.dac_volts = dac_volts;
  g_snapshot.constant_current_mode = constant_current_mode;
  g_snapshot.adc_error_count = adc_error_count;
  g_snapshot.adc_recovery_count = adc_recovery_count;
  g_snapshot.fault_flags = fault_flags;
  control_unlock();
}

bool control_get_snapshot(control_snapshot_t *snapshot)
{
  if (snapshot == NULL)
  {
    return false;
  }

  control_lock();
  *snapshot = g_snapshot;
  control_unlock();
  return true;
}

static float control_clamp_reference(float kv)
{
  if (kv < CONTROL_REFERENCE_MIN_KV)
  {
    return CONTROL_REFERENCE_MIN_KV;
  }

  if (kv > CONTROL_REFERENCE_MAX_KV)
  {
    return CONTROL_REFERENCE_MAX_KV;
  }

  return kv;
}

static void control_lock(void)
{
  if (g_context_mutex != NULL && osKernelGetState() == osKernelRunning)
  {
    (void)osMutexAcquire(g_context_mutex, osWaitForever);
    return;
  }

  (void)osKernelLock();
}

static void control_unlock(void)
{
  if (g_context_mutex != NULL && osKernelGetState() == osKernelRunning)
  {
    (void)osMutexRelease(g_context_mutex);
    return;
  }

  (void)osKernelUnlock();
}
