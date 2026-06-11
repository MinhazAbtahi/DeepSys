#include "deepsys/cpu.h"

#include <windows.h>

#include <stdbool.h>
#include <stdint.h>

static FILETIME s_prev_idle;
static FILETIME s_prev_kernel;
static FILETIME s_prev_user;
static bool s_initialized;

static uint64_t filetime_to_uint64(const FILETIME *ft)
{
  ULARGE_INTEGER u;
  u.LowPart = ft->dwLowDateTime;
  u.HighPart = ft->dwHighDateTime;
  return u.QuadPart;
}

bool cpu_init(void)
{
  if (!GetSystemTimes(&s_prev_idle, &s_prev_kernel, &s_prev_user)) {
    return false;
  }
  s_initialized = true;
  return true;
}

bool cpu_sample(double *out_usage_percent)
{
  if (!s_initialized || out_usage_percent == NULL) {
    return false;
  }

  FILETIME idle, kernel, user;
  if (!GetSystemTimes(&idle, &kernel, &user)) {
    return false;
  }

  const uint64_t idle_cur = filetime_to_uint64(&idle);
  const uint64_t kernel_cur = filetime_to_uint64(&kernel);
  const uint64_t user_cur = filetime_to_uint64(&user);

  const uint64_t idle_prev = filetime_to_uint64(&s_prev_idle);
  const uint64_t kernel_prev = filetime_to_uint64(&s_prev_kernel);
  const uint64_t user_prev = filetime_to_uint64(&s_prev_user);

  const uint64_t idle_delta = idle_cur - idle_prev;
  const uint64_t kernel_delta = kernel_cur - kernel_prev;
  const uint64_t user_delta = user_cur - user_prev;

  const uint64_t total_delta = kernel_delta + user_delta;
  if (total_delta == 0) {
    *out_usage_percent = 0.0;
  } else {
    const double usage = 100.0 * (1.0 - (double)idle_delta / (double)total_delta);
    if (usage < 0.0) {
      *out_usage_percent = 0.0;
    } else if (usage > 100.0) {
      *out_usage_percent = 100.0;
    } else {
      *out_usage_percent = usage;
    }
  }

  s_prev_idle = idle;
  s_prev_kernel = kernel;
  s_prev_user = user;

  return true;
}
