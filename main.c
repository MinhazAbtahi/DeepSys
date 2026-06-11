#include "deepsys/cpu.h"
#include "deepsys/display.h"
#include "deepsys/disk.h"
#include "deepsys/file_hook.h"
#include "deepsys/memory.h"
#include "deepsys/network.h"
#include "deepsys/process.h"
#include "deepsys/serializer.h"
#include "deepsys/stats.h"
#include "deepsys/websocket.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

static void setup_web_root(void)
{
  const char *env = getenv("DEEPSYS_WEB_ROOT");
  if (env != NULL && env[0] != '\0') {
    if (deepsys_ws_set_web_root(env)) {
      fprintf(stderr, "HTTP dashboard: serving files from %s\n", env);
    } else {
      fprintf(stderr,
              "Warning: DEEPSYS_WEB_ROOT=%s is not a directory with index.html (dashboard disabled)\n",
              env);
    }
    return;
  }

  static const char *candidates[] = {
      "frontend/dist",
      "frontend\\dist",
      "../frontend/dist",
      "..\\frontend\\dist",
      "../../frontend/dist",
      "..\\..\\frontend\\dist",
      "../../../frontend/dist",
      "..\\..\\..\\frontend\\dist",
  };
  for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
    if (deepsys_ws_set_web_root(candidates[i])) {
      fprintf(stderr, "HTTP dashboard: serving files from %s (auto-detected)\n", candidates[i]);
      return;
    }
  }
}

enum { sample_interval_ms = 1000 };

enum { process_list_cap = 512 };
enum { process_display_rows = 15 };
enum { ws_listen_port = 8765 };

static void format_bytes(char *dst, size_t dst_len, uint64_t n)
{
  if (n >= 1073741824ull) {
    (void)snprintf(dst, dst_len, "%.2f GiB", (double)n / 1073741824.0);
    return;
  }
  if (n >= 1048576ull) {
    (void)snprintf(dst, dst_len, "%.1f MiB", (double)n / 1048576.0);
    return;
  }
  if (n >= 1024ull) {
    (void)snprintf(dst, dst_len, "%.1f KiB", (double)n / 1024.0);
    return;
  }
  (void)snprintf(dst, dst_len, "%" PRIu64 " B", n);
}

int main(void)
{
  if (!cpu_init()) {
    fprintf(stderr, "cpu_init failed (GetSystemTimes)\n");
    return EXIT_FAILURE;
  }

  if (!process_init()) {
    fprintf(stderr, "process_init failed\n");
    return EXIT_FAILURE;
  }

  if (!display_timing_init()) {
    fprintf(stderr, "display_timing_init: DXGI output statistics unavailable (elite display metrics disabled)\n");
  }

  if (!file_hook_init()) {
    fprintf(stderr,
            "file_hook_init: Detours failed (elite CreateFile hooks disabled — Microsoft Detours in "
            "third_party/Detours-4.0.1 required)\n");
  }

  (void)atexit(display_timing_shutdown);
  (void)atexit(file_hook_shutdown);

  setup_web_root();

  if (!deepsys_ws_listen(ws_listen_port)) {
    fprintf(stderr, "WebSocket listen failed (port %u). Try another app using the port.\n",
            (unsigned)ws_listen_port);
    return EXIT_FAILURE;
  }
  (void)atexit(deepsys_ws_shutdown);
  fprintf(stderr, "HTTP / WebSocket  http://127.0.0.1:%u/   ws://127.0.0.1:%u/ws\n",
          (unsigned)ws_listen_port, (unsigned)ws_listen_port);

  /* First deltas need a prior sample */
  deepsys_ws_wait_ms(sample_interval_ms);

  process_entry *procs = (process_entry *)malloc(sizeof(process_entry) * process_list_cap);
  if (procs == NULL) {
    fprintf(stderr, "malloc process list failed\n");
    return EXIT_FAILURE;
  }

  for (;;) {
    double cpu = 0.0;
    if (!cpu_sample(&cpu)) {
      fprintf(stderr, "cpu_sample failed\n");
      free(procs);
      return EXIT_FAILURE;
    }

    memory_stats mem;
    if (!memory_sample(&mem)) {
      fprintf(stderr, "memory_sample failed\n");
      free(procs);
      return EXIT_FAILURE;
    }

    size_t nproc = 0;
    if (!process_collect(procs, process_list_cap, &nproc)) {
      fprintf(stderr, "process_collect failed\n");
      free(procs);
      return EXIT_FAILURE;
    }

    disk_stats disk;
    if (!disk_sample(&disk)) {
      fprintf(stderr, "disk_sample failed\n");
      free(procs);
      return EXIT_FAILURE;
    }

    network_stats net;
    if (!network_sample(&net)) {
      fprintf(stderr, "network_sample failed\n");
      free(procs);
      return EXIT_FAILURE;
    }

    char tbuf[32], ubuf[32], fbuf[32];
    format_bytes(tbuf, sizeof(tbuf), mem.total_bytes);
    format_bytes(ubuf, sizeof(ubuf), mem.used_bytes);
    format_bytes(fbuf, sizeof(fbuf), mem.free_bytes);

    printf("CPU: %.1f%%\n", cpu);
    printf("Memory: used %s / %s (free %s)\n", ubuf, tbuf, fbuf);

    printf("Disk volumes: %zu\n", disk.volume_count);
    for (size_t vi = 0; vi < disk.volume_count && vi < 8; vi++) {
      char tb[32], fb[32];
      format_bytes(tb, sizeof(tb), disk.volumes[vi].total_bytes);
      format_bytes(fb, sizeof(fb), disk.volumes[vi].free_bytes);
      printf("  %s  free %s / %s  io:%s\n", disk.volumes[vi].mount_utf8, fb, tb,
             disk.volumes[vi].io_counters_available ? "ok" : "n/a");
    }

    printf("Network ifaces (non-loopback, showing up to 8 of %zu):\n", net.interface_count);
    for (size_t ni = 0; ni < net.interface_count && ni < 8; ni++) {
      printf("  [%lu] %s  in %" PRIu64 " out %" PRIu64 "\n", (unsigned long)net.interfaces[ni].index,
             net.interfaces[ni].name_utf8, net.interfaces[ni].in_octets, net.interfaces[ni].out_octets);
    }

    display_timing_stats dsp;
    (void)display_timing_sample(&dsp);
    if (dsp.valid) {
      printf("Display timing: presents/s %.1f  sync_refresh/s %.1f\n", dsp.presents_per_sec,
             dsp.sync_refreshes_per_sec);
    }

    file_activity_stats fa;
    file_hook_snapshot(&fa);
    if (fa.count > 0) {
      printf("File hooks (this process only): %zu recent CreateFile paths\n", fa.count);
    }

    const size_t rows = nproc < process_display_rows ? nproc : process_display_rows;
    printf("Top CPU (returned %zu, showing %zu):\n", nproc, rows);
    for (size_t i = 0; i < rows; i++) {
      char mlabel[32];
      format_bytes(mlabel, sizeof(mlabel), procs[i].memory_bytes);
      printf("  %-6lu %-7.1f%% %10s  %s\n", (unsigned long)procs[i].pid, procs[i].cpu_percent, mlabel,
             procs[i].name);
    }

    const system_stats snap = {
        .cpu_usage = cpu,
        .memory = mem,
        .disk = disk,
        .network = net,
        .display = dsp,
        .file_activity = fa,
        .processes = procs,
        .process_count = nproc,
    };

    const int need = deepsys_json_system_stats(&snap, NULL, 0);
    if (need < 0) {
      fprintf(stderr, "json measure failed\n");
      free(procs);
      return EXIT_FAILURE;
    }

    char *json = (char *)malloc((size_t)need + 1u);
    if (json == NULL) {
      fprintf(stderr, "malloc json failed\n");
      free(procs);
      return EXIT_FAILURE;
    }

    const int jl = deepsys_json_system_stats(&snap, json, (size_t)need + 1u);
    if (jl < 0) {
      fprintf(stderr, "json serialize failed\n");
      free(json);
      free(procs);
      return EXIT_FAILURE;
    }

    deepsys_ws_broadcast_json(json, (size_t)jl);
    printf("%s\n\n", json);
    free(json);
    deepsys_ws_wait_ms(sample_interval_ms);
  }
}
