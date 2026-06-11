#ifndef DEEPSYS_DISK_H
#define DEEPSYS_DISK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { deepsys_disk_volume_max = 32 };
enum { deepsys_disk_mount_utf8_max = 16 };

typedef struct {
  char mount_utf8[deepsys_disk_mount_utf8_max];
  uint64_t total_bytes;
  uint64_t free_bytes;
  uint64_t used_bytes;
  /** Cumulative bytes since boot from IOCTL_DISK_PERFORMANCE; 0 if unavailable. */
  uint64_t bytes_read_total;
  uint64_t bytes_written_total;
  bool io_counters_available;
} disk_volume;

typedef struct {
  disk_volume volumes[deepsys_disk_volume_max];
  size_t volume_count;
} disk_stats;

bool disk_sample(disk_stats *out);

#endif
