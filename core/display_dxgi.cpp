#include "deepsys/display.h"

#define INITGUID
#include <dxgi.h>
#include <windows.h>

#include <cstring>

#ifdef _MSC_VER
#pragma comment(lib, "dxgi.lib")
#endif

static IDXGIFactory *s_factory = nullptr;
static IDXGIAdapter *s_adapter = nullptr;
static IDXGIOutput *s_output = nullptr;

static DXGI_FRAME_STATISTICS s_prev_stat{};
static LARGE_INTEGER s_prev_qpc{};
static bool s_have_prev = false;

extern "C" bool display_timing_init(void)
{
  if (s_output != nullptr) {
    return true;
  }

  s_have_prev = false;
  memset(&s_prev_stat, 0, sizeof(s_prev_stat));
  s_prev_qpc.QuadPart = 0;

  IDXGIFactory *factory = nullptr;
  const HRESULT hr = CreateDXGIFactory(IID_IDXGIFactory, reinterpret_cast<void **>(&factory));
  if (FAILED(hr) || factory == nullptr) {
    return false;
  }

  IDXGIAdapter *adapter = nullptr;
  const HRESULT hr2 = factory->EnumAdapters(0, &adapter);
  if (FAILED(hr2) || adapter == nullptr) {
    factory->Release();
    return false;
  }

  IDXGIOutput *output = nullptr;
  for (UINT i = 0;; i++) {
    HRESULT hr3 = adapter->EnumOutputs(i, &output);
    if (hr3 == DXGI_ERROR_NOT_FOUND) {
      break;
    }
    if (SUCCEEDED(hr3) && output != nullptr) {
      break;
    }
    if (output != nullptr) {
      output->Release();
      output = nullptr;
    }
  }

  if (output == nullptr) {
    adapter->Release();
    factory->Release();
    return false;
  }

  s_factory = factory;
  s_adapter = adapter;
  s_output = output;
  return true;
}

extern "C" void display_timing_shutdown(void)
{
  if (s_output != nullptr) {
    s_output->Release();
    s_output = nullptr;
  }
  if (s_adapter != nullptr) {
    s_adapter->Release();
    s_adapter = nullptr;
  }
  if (s_factory != nullptr) {
    s_factory->Release();
    s_factory = nullptr;
  }
  s_have_prev = false;
}

extern "C" bool display_timing_sample(display_timing_stats *out)
{
  if (out == nullptr) {
    return false;
  }
  memset(out, 0, sizeof(*out));

  if (s_output == nullptr) {
    out->valid = false;
    return true;
  }

  DXGI_FRAME_STATISTICS cur{};
  HRESULT hr = s_output->GetFrameStatistics(&cur);
  if (FAILED(hr)) {
    out->valid = false;
    return true;
  }

  LARGE_INTEGER qpc{};
  if (!QueryPerformanceCounter(&qpc)) {
    out->valid = false;
    return true;
  }

  out->valid = true;
  out->present_total = cur.PresentCount;
  out->refresh_total = cur.SyncRefreshCount;

  if (!s_have_prev) {
    s_prev_stat = cur;
    s_prev_qpc = qpc;
    s_have_prev = true;
    out->presents_per_sec = 0.0;
    out->sync_refreshes_per_sec = 0.0;
    return true;
  }

  LARGE_INTEGER freq{};
  if (!QueryPerformanceFrequency(&freq) || freq.QuadPart == 0) {
    s_prev_stat = cur;
    s_prev_qpc = qpc;
    return true;
  }

  const double dt = static_cast<double>(qpc.QuadPart - s_prev_qpc.QuadPart) / static_cast<double>(freq.QuadPart);
  if (dt > 1e-6) {
    const unsigned int dp =
        cur.PresentCount >= s_prev_stat.PresentCount ? cur.PresentCount - s_prev_stat.PresentCount : 0;
    const unsigned int dr = cur.SyncRefreshCount >= s_prev_stat.SyncRefreshCount
                                ? cur.SyncRefreshCount - s_prev_stat.SyncRefreshCount
                                : 0;
    out->presents_per_sec = static_cast<double>(dp) / dt;
    out->sync_refreshes_per_sec = static_cast<double>(dr) / dt;
  }

  s_prev_stat = cur;
  s_prev_qpc = qpc;
  return true;
}
