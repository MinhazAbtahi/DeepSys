#ifndef DEEPSYS_STATS_H
#define DEEPSYS_STATS_H

#include "deepsys/display.h"
#include "deepsys/disk.h"
#include "deepsys/file_hook.h"
#include "deepsys/memory.h"
#include "deepsys/network.h"
#include "deepsys/process.h"

#include <stddef.h>

typedef struct {
  double cpu_usage;
  memory_stats memory;
  disk_stats disk;
  network_stats network;
  display_timing_stats display;
  file_activity_stats file_activity;
  const process_entry *processes;
  size_t process_count;
} system_stats;

#endif
