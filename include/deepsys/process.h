#ifndef DEEPSYS_PROCESS_H
#define DEEPSYS_PROCESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <windows.h>

enum { deepsys_process_name_max = 260 };

typedef struct {
  DWORD pid;
  char name[deepsys_process_name_max];
  double cpu_percent;
  uint64_t memory_bytes;
} process_entry;

/**
 * Must be called before process_collect. Seeds system/process time baselines.
 */
bool process_init(void);

/**
 * Fills up to buf_cap entries with running processes. cpu_percent is computed
 * from GetProcessTimes deltas vs the previous collect (or init); first collect
 * reports 0 CPU for all. PIDs that cannot be opened are skipped.
 */
bool process_collect(process_entry *buf, size_t buf_cap, size_t *out_count);

#endif
