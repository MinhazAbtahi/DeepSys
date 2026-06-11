#include "deepsys/memory.h"

#include <windows.h>

#include <stdbool.h>

bool memory_sample(memory_stats *out)
{
  if (out == NULL) {
    return false;
  }

  MEMORYSTATUSEX st = {0};
  st.dwLength = sizeof(st);
  if (!GlobalMemoryStatusEx(&st)) {
    return false;
  }

  out->total_bytes = st.ullTotalPhys;
  out->free_bytes = st.ullAvailPhys;
  if (st.ullTotalPhys >= st.ullAvailPhys) {
    out->used_bytes = st.ullTotalPhys - st.ullAvailPhys;
  } else {
    out->used_bytes = 0;
  }

  return true;
}
