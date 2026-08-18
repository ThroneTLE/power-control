#include "ui_fault_text.h"

#include "control_context.h"

/* Ordered by severity: the first matching entry wins in the banner. */
static const ui_fault_descriptor_t fault_table[UI_FAULT_TEXT_COUNT] = {
    {
        CONTROL_FAULT_ADC_IO,
        "E04",
        "ADC SPI transfer failed",
        "Output is off. Check ADS1220 wiring; recovery is retried automatically.",
    },
    {
        CONTROL_FAULT_DAC_IO,
        "E05",
        "DAC I2C transfer failed",
        "Check AD5693R wiring and power, then reset the fault.",
    },
    {
        CONTROL_FAULT_ADC_INIT,
        "E02",
        "ADS1220 not detected on SPI2",
        "Verify SPI2 and ADS1220 power; recovery is retried automatically.",
    },
    {
        CONTROL_FAULT_DAC_INIT,
        "E03",
        "AD5693R initialization failed on I2C1",
        "Verify the DAC power, I2C address strap, wiring, and bus pull-ups.",
    },
    {
        CONTROL_FAULT_PID,
        "E06",
        "Controller gains rejected at startup",
        "Review PID limits in the firmware configuration.",
    },
    {
        CONTROL_FAULT_CONTEXT,
        "E01",
        "Shared control state failed to start",
        "Insufficient RTOS resources; power-cycle the unit.",
    },
};

const ui_fault_descriptor_t *ui_fault_descriptor_at(size_t index)
{
  if (index >= UI_FAULT_TEXT_COUNT)
  {
    return NULL;
  }

  return &fault_table[index];
}

static const ui_fault_descriptor_t *ui_fault_primary(uint32_t flags)
{
  if (flags == CONTROL_FAULT_NONE)
  {
    return NULL;
  }

  for (size_t i = 0U; i < UI_FAULT_TEXT_COUNT; ++i)
  {
    if ((flags & fault_table[i].mask) != 0U)
    {
      return &fault_table[i];
    }
  }

  return NULL;
}

const char *ui_fault_primary_summary(uint32_t flags)
{
  const ui_fault_descriptor_t *descriptor = ui_fault_primary(flags);

  if (descriptor != NULL)
  {
    return descriptor->summary;
  }

  return (flags == CONTROL_FAULT_NONE) ? "No active faults" : "Unclassified fault reported";
}

const char *ui_fault_primary_code(uint32_t flags)
{
  const ui_fault_descriptor_t *descriptor = ui_fault_primary(flags);

  if (descriptor != NULL)
  {
    return descriptor->code;
  }

  return (flags == CONTROL_FAULT_NONE) ? NULL : "E00";
}

const char *ui_fault_primary_remedy(uint32_t flags)
{
  const ui_fault_descriptor_t *descriptor = ui_fault_primary(flags);

  if (descriptor != NULL)
  {
    return descriptor->remedy;
  }

  return (flags == CONTROL_FAULT_NONE) ? NULL : "Unexpected fault bit; capture the raw code and report it.";
}

uint32_t ui_fault_active_count(uint32_t flags)
{
  uint32_t count = 0U;

  while (flags != 0U)
  {
    flags &= (flags - 1U);
    ++count;
  }

  return count;
}
