#include "deepsys/disk.h"

#include <windows.h>
#include <ntdddisk.h>
#include <winioctl.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static bool utf16_mount_to_utf8(const wchar_t *mount, char *out, size_t out_len)
{
  if (out_len == 0) {
    return false;
  }
  out[0] = '\0';
  const int n = WideCharToMultiByte(CP_UTF8, 0, mount, -1, out, (int)out_len - 1, NULL, NULL);
  if (n <= 0) {
    return false;
  }
  out[out_len - 1] = '\0';
  return true;
}

static bool disk_perf_volume(const wchar_t *mount_root, uint64_t *read_b, uint64_t *write_b, bool *ok)
{
  *read_b = 0;
  *write_b = 0;
  *ok = false;

  if (mount_root[0] == L'\0' || mount_root[1] != L':' || mount_root[2] != L'\\') {
    return true;
  }

  const wchar_t letter = mount_root[0];
  if (!((letter >= L'a' && letter <= L'z') || (letter >= L'A' && letter <= L'Z'))) {
    return true;
  }

  wchar_t device[8];
  device[0] = L'\\';
  device[1] = L'\\';
  device[2] = L'.';
  device[3] = L'\\';
  device[4] = letter;
  device[5] = L':';
  device[6] = L'\0';

  HANDLE h = CreateFileW(device, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) {
    return true;
  }

  DISK_PERFORMANCE perf = {0};
  DWORD br = 0;
  const BOOL io_ok =
      DeviceIoControl(h, IOCTL_DISK_PERFORMANCE, NULL, 0, &perf, sizeof(perf), &br, NULL);
  CloseHandle(h);

  if (!io_ok || br < sizeof(perf)) {
    return true;
  }

  *read_b = (uint64_t)perf.BytesRead.QuadPart;
  *write_b = (uint64_t)perf.BytesWritten.QuadPart;
  *ok = true;
  return true;
}

bool disk_sample(disk_stats *out)
{
  if (out == NULL) {
    return false;
  }

  out->volume_count = 0;

  wchar_t buf[4096];
  const DWORD buf_chars = (DWORD)(sizeof(buf) / sizeof(buf[0]));
  const DWORD got = GetLogicalDriveStringsW(buf_chars, buf);
  if (got == 0 || got >= buf_chars) {
    return false;
  }

  const wchar_t *p = buf;
  while (*p != L'\0' && out->volume_count < deepsys_disk_volume_max) {
    const UINT dt = GetDriveTypeW(p);
    if (dt != DRIVE_FIXED && dt != DRIVE_REMOVABLE) {
      p += wcslen(p) + 1;
      continue;
    }

    ULARGE_INTEGER free_caller = {0};
    ULARGE_INTEGER total = {0};
    ULARGE_INTEGER free_total = {0};
    if (!GetDiskFreeSpaceExW(p, &free_caller, &total, &free_total)) {
      p += wcslen(p) + 1;
      continue;
    }

    disk_volume *v = &out->volumes[out->volume_count];
    memset(v, 0, sizeof(*v));

    if (!utf16_mount_to_utf8(p, v->mount_utf8, sizeof(v->mount_utf8))) {
      (void)snprintf(v->mount_utf8, sizeof(v->mount_utf8), "?");
    }

    v->total_bytes = total.QuadPart;
    v->free_bytes = free_total.QuadPart;
    if (total.QuadPart >= free_total.QuadPart) {
      v->used_bytes = total.QuadPart - free_total.QuadPart;
    }

    uint64_t rb = 0;
    uint64_t wb = 0;
    bool iook = false;
    (void)disk_perf_volume(p, &rb, &wb, &iook);
    v->bytes_read_total = rb;
    v->bytes_written_total = wb;
    v->io_counters_available = iook;

    out->volume_count++;
    p += wcslen(p) + 1;
  }

  return true;
}
