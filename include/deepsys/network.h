#ifndef DEEPSYS_NETWORK_H
#define DEEPSYS_NETWORK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { deepsys_net_if_max = 64 };
enum { deepsys_net_if_name_max = 256 };

typedef struct {
  uint32_t index;
  char name_utf8[deepsys_net_if_name_max];
  uint64_t in_octets;
  uint64_t out_octets;
} net_interface;

typedef struct {
  net_interface interfaces[deepsys_net_if_max];
  size_t interface_count;
} network_stats;

bool network_sample(network_stats *out);

#endif
