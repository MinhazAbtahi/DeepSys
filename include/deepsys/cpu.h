#ifndef DEEPSYS_CPU_H
#define DEEPSYS_CPU_H

#include <stdbool.h>

/**
 * System-wide CPU usage in percent [0, 100], based on two samples from GetSystemTimes.
 * Call cpu_init(), then cpu_sample() twice with an interval (e.g. Sleep(500)) before
 * the first meaningful result.
 */
bool cpu_init(void);
bool cpu_sample(double *out_usage_percent);

#endif
