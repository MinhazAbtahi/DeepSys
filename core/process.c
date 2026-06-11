#include "deepsys/process.h"

#include <windows.h>
#include <psapi.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _MSC_VER
#pragma comment(lib, "Psapi.lib")
#endif

typedef struct {
  DWORD pid;
  uint64_t kernel;
  uint64_t user;
} proc_time_snap;

static FILETIME s_prev_sys_kernel;
static FILETIME s_prev_sys_user;
static proc_time_snap *s_prev = NULL;
static size_t s_prev_count = 0;
static bool s_initialized;

static uint64_t filetime_to_uint64(const FILETIME *ft)
{
  ULARGE_INTEGER u;
  u.LowPart = ft->dwLowDateTime;
  u.HighPart = ft->dwHighDateTime;
  return u.QuadPart;
}

static proc_time_snap *find_snap(DWORD pid)
{
  for (size_t i = 0; i < s_prev_count; i++) {
    if (s_prev[i].pid == pid) {
      return &s_prev[i];
    }
  }
  return NULL;
}

static int cmp_cpu_desc(const void *a, const void *b)
{
  const process_entry *pa = (const process_entry *)a;
  const process_entry *pb = (const process_entry *)b;
  if (pa->cpu_percent > pb->cpu_percent) {
    return -1;
  }
  if (pa->cpu_percent < pb->cpu_percent) {
    return 1;
  }
  return 0;
}

static bool set_name(process_entry *e, HANDLE ph, DWORD pid)
{
  wchar_t path[32768];
  DWORD sz = (DWORD)(sizeof(path) / sizeof(path[0]));
  if (!QueryFullProcessImageNameW(ph, 0, path, &sz)) {
    (void)snprintf(e->name, sizeof(e->name), "pid_%lu", (unsigned long)pid);
    return true;
  }

  const wchar_t *base = path;
  const wchar_t *slash = wcsrchr(path, L'\\');
  if (slash != NULL && slash[1] != L'\0') {
    base = slash + 1;
  }

  e->name[0] = '\0';
  const int n = WideCharToMultiByte(CP_UTF8, 0, base, -1, e->name, (int)sizeof(e->name) - 1,
                                    NULL, NULL);
  if (n <= 0) {
    (void)snprintf(e->name, sizeof(e->name), "pid_%lu", (unsigned long)pid);
  } else {
    e->name[sizeof(e->name) - 1] = '\0';
  }

  return true;
}

static bool append_entry(process_entry **list, size_t *len, size_t *cap, const process_entry *e)
{
  if (*len == SIZE_MAX) {
    return false;
  }
  if (*len >= *cap) {
    size_t ncap = *cap ? (*cap * 2u) : 64u;
    if (ncap < *len + 1) {
      ncap = *len + 1;
    }
    void *p = realloc(*list, ncap * sizeof(**list));
    if (p == NULL) {
      return false;
    }
    *list = (process_entry *)p;
    *cap = ncap;
  }
  (*list)[*len] = *e;
  (*len)++;
  return true;
}

bool process_init(void)
{
  FILETIME idle;
  if (!GetSystemTimes(&idle, &s_prev_sys_kernel, &s_prev_sys_user)) {
    return false;
  }
  free(s_prev);
  s_prev = NULL;
  s_prev_count = 0;
  s_initialized = true;
  return true;
}

bool process_collect(process_entry *buf, size_t buf_cap, size_t *out_count)
{
  if (!s_initialized || out_count == NULL || buf == NULL || buf_cap == 0) {
    return false;
  }

  FILETIME idle, sk, su;
  if (!GetSystemTimes(&idle, &sk, &su)) {
    return false;
  }
  (void)idle;

  const uint64_t sys_k0 = filetime_to_uint64(&s_prev_sys_kernel);
  const uint64_t sys_u0 = filetime_to_uint64(&s_prev_sys_user);
  const uint64_t sys_k1 = filetime_to_uint64(&sk);
  const uint64_t sys_u1 = filetime_to_uint64(&su);
  const uint64_t sys_denom = (sys_k1 - sys_k0) + (sys_u1 - sys_u0);

  DWORD cb = 4096 * sizeof(DWORD);
  DWORD *pids = (DWORD *)malloc(cb);
  if (pids == NULL) {
    return false;
  }

  DWORD needed = 0;
  for (;;) {
    if (EnumProcesses(pids, cb, &needed)) {
      break;
    }
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
      free(pids);
      return false;
    }
    size_t next = (size_t)cb * 2u;
    void *np = realloc(pids, next);
    if (np == NULL) {
      free(pids);
      return false;
    }
    pids = (DWORD *)np;
    cb = (DWORD)next;
  }

  proc_time_snap *next_snaps = NULL;
  size_t next_count = 0;
  size_t next_cap = 0;

  process_entry *all = NULL;
  size_t all_len = 0;
  size_t all_cap = 0;

  const DWORD nproc = needed / sizeof(DWORD);

  for (DWORD i = 0; i < nproc; i++) {
    const DWORD pid = pids[i];
    if (pid == 0) {
      continue;
    }

    const DWORD access = PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ;
    HANDLE ph = OpenProcess(access, FALSE, pid);
    if (ph == NULL) {
      continue;
    }

    FILETIME cre, ex, pk, pu;
    if (!GetProcessTimes(ph, &cre, &ex, &pk, &pu)) {
      CloseHandle(ph);
      continue;
    }

    const uint64_t pkn = filetime_to_uint64(&pk);
    const uint64_t pun = filetime_to_uint64(&pu);

    proc_time_snap *old = find_snap(pid);
    double cpu = 0.0;
    if (old != NULL && sys_denom > 0) {
      const uint64_t pd = (pkn - old->kernel) + (pun - old->user);
      cpu = 100.0 * (double)pd / (double)sys_denom;
      if (cpu < 0.0) {
        cpu = 0.0;
      }
    }

    PROCESS_MEMORY_COUNTERS_EX pmc = {0};
    pmc.cb = sizeof(pmc);
    uint64_t ws = 0;
    if (GetProcessMemoryInfo(ph, (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc))) {
      ws = pmc.WorkingSetSize;
    }

    process_entry ent = {0};
    ent.pid = pid;
    ent.cpu_percent = cpu;
    ent.memory_bytes = ws;
    (void)set_name(&ent, ph, pid);

    if (!append_entry(&all, &all_len, &all_cap, &ent)) {
      CloseHandle(ph);
      free(pids);
      free(all);
      if (next_snaps != NULL) {
        free(next_snaps);
      }
      return false;
    }

    if (next_count >= next_cap) {
      size_t ncap = next_cap ? (next_cap * 2u) : 128u;
      void *np = realloc(next_snaps, ncap * sizeof(*next_snaps));
      if (np == NULL) {
        CloseHandle(ph);
        free(pids);
        free(all);
        free(next_snaps);
        return false;
      }
      next_snaps = (proc_time_snap *)np;
      next_cap = ncap;
    }
    next_snaps[next_count].pid = pid;
    next_snaps[next_count].kernel = pkn;
    next_snaps[next_count].user = pun;
    next_count++;

    CloseHandle(ph);
  }

  free(pids);

  free(s_prev);
  s_prev = next_snaps;
  s_prev_count = next_count;

  s_prev_sys_kernel = sk;
  s_prev_sys_user = su;

  if (all_len > 0) {
    qsort(all, all_len, sizeof(*all), cmp_cpu_desc);
  }

  const size_t copy_n = all_len < buf_cap ? all_len : buf_cap;
  if (copy_n > 0) {
    memcpy(buf, all, copy_n * sizeof(*buf));
  }

  free(all);

  *out_count = copy_n;
  return true;
}
