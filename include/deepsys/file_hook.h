#ifndef DEEPSYS_FILE_HOOK_H
#define DEEPSYS_FILE_HOOK_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { deepsys_file_hook_path_max = 512 };
enum { deepsys_file_hook_entries_max = 48 };

typedef struct {
  char path_utf8[deepsys_file_hook_path_max];
  char api[24];
} file_hook_entry;

typedef struct {
  file_hook_entry items[deepsys_file_hook_entries_max];
  size_t count;
} file_activity_stats;

/**
 * Install Detours on CreateFileA/W in this process (demo scope: DeepSys only).
 * Safe to call once; returns false if hooks could not be attached.
 */
bool file_hook_init(void);
void file_hook_shutdown(void);

/** Snapshot recent events (newest last). */
void file_hook_snapshot(file_activity_stats *out);

#ifdef __cplusplus
}
#endif

#endif
