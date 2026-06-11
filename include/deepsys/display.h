#ifndef DEEPSYS_DISPLAY_H
#define DEEPSYS_DISPLAY_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  bool valid;
  /** DXGI cumulative present count on the chosen output (since boot). */
  unsigned int present_total;
  unsigned int refresh_total;
  /** Estimated rates from deltas vs QueryPerformanceCounter over the sample interval. */
  double presents_per_sec;
  double sync_refreshes_per_sec;
} display_timing_stats;

bool display_timing_init(void);
void display_timing_shutdown(void);
bool display_timing_sample(display_timing_stats *out);

#ifdef __cplusplus
}
#endif

#endif
