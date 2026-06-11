#ifndef DEEPSYS_SERIALIZER_H
#define DEEPSYS_SERIALIZER_H

#include "deepsys/stats.h"

#include <stddef.h>

/**
 * Serializes a snapshot to a single JSON object (no extra whitespace).
 * If out is NULL, returns the number of bytes required to hold the payload
 * excluding the terminating NUL. If out is non-NULL, writes at most out_cap bytes
 * including a trailing NUL when out_cap > 0; returns the number of characters
 * in the JSON string (excluding NUL) on success, or -1 if the buffer is too small.
 */
int deepsys_json_system_stats(const system_stats *stats, char *out, size_t out_cap);

#endif
