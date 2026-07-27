#ifndef UI_FAULT_TEXT_H
#define UI_FAULT_TEXT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

/**
 * Number of distinct fault bits described by this module.
 */
#define UI_FAULT_TEXT_COUNT 4U

typedef struct
{
  uint32_t mask;
  const char *code;
  const char *summary;
  const char *remedy;
} ui_fault_descriptor_t;

/**
 * Descriptor for a single fault bit, or NULL when the index is out of range.
 * Iterate 0..UI_FAULT_TEXT_COUNT-1 to render a full fault list.
 */
const ui_fault_descriptor_t *ui_fault_descriptor_at(size_t index);

/**
 * Human readable summary of the highest priority bit set in flags.
 * Returns "No active faults" when flags is CONTROL_FAULT_NONE.
 */
const char *ui_fault_primary_summary(uint32_t flags);

/**
 * Short code (e.g. "E02") of the highest priority bit set in flags,
 * or NULL when no fault is active.
 */
const char *ui_fault_primary_code(uint32_t flags);

/**
 * Suggested operator action for the highest priority active bit,
 * or NULL when no fault is active.
 */
const char *ui_fault_primary_remedy(uint32_t flags);

/**
 * Count of fault bits currently set in flags, including bits this module
 * does not describe.
 */
uint32_t ui_fault_active_count(uint32_t flags);

#ifdef __cplusplus
}
#endif

#endif /* UI_FAULT_TEXT_H */
