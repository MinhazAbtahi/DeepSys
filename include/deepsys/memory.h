#ifndef DEEPSYS_MEMORY_H
#define DEEPSYS_MEMORY_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint64_t total_bytes;
  uint64_t used_bytes;
  uint64_t free_bytes;
} memory_stats;

bool memory_sample(memory_stats *out);

#endif
