#include "deepsys/file_hook.h"

#include <windows.h>

#include <detours.h>

#include <cstring>

namespace {

HANDLE(WINAPI *True_CreateFileW)(LPCWSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
                                 LPSECURITY_ATTRIBUTES lpSecurityAttributes, DWORD dwCreationDisposition,
                                 DWORD dwFlagsAndAttributes, HANDLE hTemplateFile) = CreateFileW;

HANDLE(WINAPI *True_CreateFileA)(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
                                 LPSECURITY_ATTRIBUTES lpSecurityAttributes, DWORD dwCreationDisposition,
                                 DWORD dwFlagsAndAttributes, HANDLE hTemplateFile) = CreateFileA;

CRITICAL_SECTION g_cs;
bool g_cs_ready = false;
bool g_hooks = false;

enum { ring_cap = 128 };

char g_path_utf8[ring_cap][deepsys_file_hook_path_max];
char g_api[ring_cap][24];
size_t g_ring_head = 0;
size_t g_ring_count = 0;

void ring_push_utf8(const char *utf8, const char *api_name)
{
  if (!g_cs_ready) {
    return;
  }
  EnterCriticalSection(&g_cs);
  const size_t idx = (g_ring_head + g_ring_count) % ring_cap;
  if (g_ring_count < ring_cap) {
    g_ring_count++;
  } else {
    g_ring_head = (g_ring_head + 1) % ring_cap;
  }
  strncpy_s(g_path_utf8[idx], utf8, _TRUNCATE);
  strncpy_s(g_api[idx], api_name, _TRUNCATE);
  LeaveCriticalSection(&g_cs);
}

void ring_push_wide(LPCWSTR wide, const char *api_name)
{
  char buf[deepsys_file_hook_path_max];
  buf[0] = '\0';
  if (wide != nullptr) {
    (void)WideCharToMultiByte(CP_UTF8, 0, wide, -1, buf, (int)sizeof(buf), nullptr, nullptr);
  }
  ring_push_utf8(buf, api_name);
}

void ring_push_narrow(LPCSTR narrow, const char *api_name)
{
  char buf[deepsys_file_hook_path_max];
  buf[0] = '\0';
  if (narrow != nullptr) {
    strncpy_s(buf, narrow, _TRUNCATE);
  }
  ring_push_utf8(buf, api_name);
}

HANDLE WINAPI Hook_CreateFileW(LPCWSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
                                 LPSECURITY_ATTRIBUTES lpSecurityAttributes, DWORD dwCreationDisposition,
                                 DWORD dwFlagsAndAttributes, HANDLE hTemplateFile)
{
  ring_push_wide(lpFileName, "CreateFileW");
  return True_CreateFileW(lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes, dwCreationDisposition,
                          dwFlagsAndAttributes, hTemplateFile);
}

HANDLE WINAPI Hook_CreateFileA(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
                               LPSECURITY_ATTRIBUTES lpSecurityAttributes, DWORD dwCreationDisposition,
                               DWORD dwFlagsAndAttributes, HANDLE hTemplateFile)
{
  ring_push_narrow(lpFileName, "CreateFileA");
  return True_CreateFileA(lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes, dwCreationDisposition,
                          dwFlagsAndAttributes, hTemplateFile);
}

}  // namespace

extern "C" bool file_hook_init(void)
{
  if (g_hooks) {
    return true;
  }

  InitializeCriticalSection(&g_cs);
  g_cs_ready = true;

  LONG err = DetourTransactionBegin();
  if (err != NO_ERROR) {
    DeleteCriticalSection(&g_cs);
    g_cs_ready = false;
    return false;
  }
  err = DetourUpdateThread(GetCurrentThread());
  if (err != NO_ERROR) {
    (void)DetourTransactionAbort();
    DeleteCriticalSection(&g_cs);
    g_cs_ready = false;
    return false;
  }

  err = DetourAttach(reinterpret_cast<PVOID *>(&True_CreateFileW), Hook_CreateFileW);
  if (err != NO_ERROR) {
    (void)DetourTransactionAbort();
    DeleteCriticalSection(&g_cs);
    g_cs_ready = false;
    return false;
  }

  err = DetourAttach(reinterpret_cast<PVOID *>(&True_CreateFileA), Hook_CreateFileA);
  if (err != NO_ERROR) {
    (void)DetourTransactionAbort();
    DeleteCriticalSection(&g_cs);
    g_cs_ready = false;
    return false;
  }

  err = DetourTransactionCommit();
  if (err != NO_ERROR) {
    DeleteCriticalSection(&g_cs);
    g_cs_ready = false;
    return false;
  }

  g_hooks = true;
  return true;
}

extern "C" void file_hook_shutdown(void)
{
  if (!g_hooks) {
    return;
  }

  (void)DetourTransactionBegin();
  (void)DetourUpdateThread(GetCurrentThread());
  (void)DetourDetach(reinterpret_cast<PVOID *>(&True_CreateFileW), Hook_CreateFileW);
  (void)DetourDetach(reinterpret_cast<PVOID *>(&True_CreateFileA), Hook_CreateFileA);
  (void)DetourTransactionCommit();

  g_hooks = false;

  if (g_cs_ready) {
    DeleteCriticalSection(&g_cs);
    g_cs_ready = false;
  }
}

extern "C" void file_hook_snapshot(file_activity_stats *out)
{
  if (out == nullptr) {
    return;
  }
  memset(out, 0, sizeof(*out));

  if (!g_cs_ready) {
    return;
  }

  EnterCriticalSection(&g_cs);

  const size_t n = g_ring_count;
  const size_t want =
      n < deepsys_file_hook_entries_max ? n : deepsys_file_hook_entries_max;
  if (want == 0) {
    LeaveCriticalSection(&g_cs);
    return;
  }

  const size_t skip = (n > want) ? (n - want) : 0;
  const size_t start = (g_ring_head + skip) % ring_cap;
  for (size_t i = 0; i < want; i++) {
    const size_t idx = (start + i) % ring_cap;
    strncpy_s(out->items[i].path_utf8, deepsys_file_hook_path_max, g_path_utf8[idx], _TRUNCATE);
    strncpy_s(out->items[i].api, sizeof(out->items[i].api), g_api[idx], _TRUNCATE);
  }
  out->count = want;

  LeaveCriticalSection(&g_cs);
}
