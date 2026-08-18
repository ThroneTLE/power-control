#ifndef PID_SETTINGS_H
#define PID_SETTINGS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

#define PID_SETTINGS_DEFAULT_KP 0.5f
#define PID_SETTINGS_DEFAULT_KI 0.2f
#define PID_SETTINGS_DEFAULT_KD 0.0f

#define PID_SETTINGS_KP_MIN 0.0f
#define PID_SETTINGS_KP_MAX 20.0f
#define PID_SETTINGS_KI_MIN 0.0f
#define PID_SETTINGS_KI_MAX 10.0f
#define PID_SETTINGS_KD_MIN 0.0f
#define PID_SETTINGS_KD_MAX 5.0f

typedef struct
{
  float kp;
  float ki;
  float kd;
} pid_settings_t;

void pid_settings_set_defaults(pid_settings_t *settings);
bool pid_settings_is_valid(const pid_settings_t *settings);
bool pid_settings_load(pid_settings_t *settings, uint32_t *sequence);
bool pid_settings_save(const pid_settings_t *settings, uint32_t *sequence);

#ifdef __cplusplus
}
#endif

#endif /* PID_SETTINGS_H */
