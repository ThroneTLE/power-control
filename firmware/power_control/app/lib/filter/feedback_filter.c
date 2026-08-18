#include "feedback_filter.h"

#define FEEDBACK_FILTER_ALPHA_MIN 0.0f
#define FEEDBACK_FILTER_ALPHA_MAX 1.0f

static float feedback_filter_clamp_alpha(float alpha);
static float feedback_filter_abs(float value);
static float feedback_filter_median5(const float values[FEEDBACK_FILTER_MEDIAN_WINDOW]);

void feedback_filter_init(feedback_filter_t *filter,
                          float slow_alpha,
                          float fast_alpha,
                          float fast_threshold,
                          float initial_value)
{
  if (filter == 0)
  {
    return;
  }

  filter->slow_alpha = feedback_filter_clamp_alpha(slow_alpha);
  filter->fast_alpha = feedback_filter_clamp_alpha(fast_alpha);
  if (filter->fast_alpha < filter->slow_alpha)
  {
    filter->fast_alpha = filter->slow_alpha;
  }
  filter->fast_threshold = (fast_threshold > 0.0f) ? fast_threshold : 0.0f;
  for (uint8_t i = 0U; i < FEEDBACK_FILTER_MEDIAN_WINDOW; ++i)
  {
    filter->samples[i] = initial_value;
  }
  filter->output = initial_value;
  filter->next_index = 0U;
  filter->initialized = 0U;
}

float feedback_filter_update(feedback_filter_t *filter, float input)
{
  float median = input;
  float delta = 0.0f;
  float alpha = 0.0f;

  if (filter == 0)
  {
    return input;
  }

  if (filter->initialized == 0U)
  {
    for (uint8_t i = 0U; i < FEEDBACK_FILTER_MEDIAN_WINDOW; ++i)
    {
      filter->samples[i] = input;
    }
    filter->output = input;
    filter->next_index = 0U;
    filter->initialized = 1U;
    return filter->output;
  }

  filter->samples[filter->next_index] = input;
  filter->next_index = (uint8_t)((filter->next_index + 1U) % FEEDBACK_FILTER_MEDIAN_WINDOW);
  median = feedback_filter_median5(filter->samples);
  delta = median - filter->output;
  alpha = (feedback_filter_abs(delta) >= filter->fast_threshold) ? filter->fast_alpha : filter->slow_alpha;
  filter->output += alpha * delta;
  return filter->output;
}

float feedback_filter_get_output(const feedback_filter_t *filter)
{
  if (filter == 0)
  {
    return 0.0f;
  }

  return filter->output;
}

void feedback_filter_reset(feedback_filter_t *filter, float value)
{
  if (filter == 0)
  {
    return;
  }

  for (uint8_t i = 0U; i < FEEDBACK_FILTER_MEDIAN_WINDOW; ++i)
  {
    filter->samples[i] = value;
  }
  filter->output = value;
  filter->next_index = 0U;
  filter->initialized = 0U;
}

static float feedback_filter_clamp_alpha(float alpha)
{
  if (alpha < FEEDBACK_FILTER_ALPHA_MIN)
  {
    return FEEDBACK_FILTER_ALPHA_MIN;
  }

  if (alpha > FEEDBACK_FILTER_ALPHA_MAX)
  {
    return FEEDBACK_FILTER_ALPHA_MAX;
  }

  return alpha;
}

static float feedback_filter_abs(float value)
{
  return (value >= 0.0f) ? value : -value;
}

static float feedback_filter_median5(const float values[FEEDBACK_FILTER_MEDIAN_WINDOW])
{
  float sorted[FEEDBACK_FILTER_MEDIAN_WINDOW];

  for (uint8_t i = 0U; i < FEEDBACK_FILTER_MEDIAN_WINDOW; ++i)
  {
    sorted[i] = values[i];
  }

  for (uint8_t i = 1U; i < FEEDBACK_FILTER_MEDIAN_WINDOW; ++i)
  {
    const float value = sorted[i];
    uint8_t j = i;

    while (j > 0U && sorted[j - 1U] > value)
    {
      sorted[j] = sorted[j - 1U];
      --j;
    }
    sorted[j] = value;
  }

  return sorted[FEEDBACK_FILTER_MEDIAN_WINDOW / 2U];
}
