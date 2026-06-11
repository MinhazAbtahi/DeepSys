#include "deepsys/serializer.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
  char *buf;
  size_t cap;
  size_t len;
} wbuf;

static void w_putc(wbuf *w, char c)
{
  if (w->buf != NULL && w->len + 1 < w->cap) {
    w->buf[w->len] = c;
  }
  w->len++;
}

static void w_puts(wbuf *w, const char *s)
{
  while (*s != '\0') {
    w_putc(w, *s++);
  }
}

static void w_json_string(wbuf *w, const char *s)
{
  w_putc(w, '"');
  for (; *s != '\0'; s++) {
    const unsigned char c = (unsigned char)*s;
    if (c == '"') {
      w_puts(w, "\\\"");
    } else if (c == '\\') {
      w_puts(w, "\\\\");
    } else if (c < 0x20u) {
      char tmp[8];
      (void)snprintf(tmp, sizeof(tmp), "\\u%04x", (unsigned int)c);
      w_puts(w, tmp);
    } else {
      w_putc(w, (char)c);
    }
  }
  w_putc(w, '"');
}

static void w_printf(wbuf *w, const char *fmt, ...)
{
  char tmp[512];
  va_list ap;
  va_start(ap, fmt);
  const int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
  va_end(ap);
  if (n < 0) {
    return;
  }
  const int lim = n < (int)sizeof(tmp) ? n : (int)sizeof(tmp);
  for (int i = 0; i < lim; i++) {
    w_putc(w, tmp[i]);
  }
}

int deepsys_json_system_stats(const system_stats *stats, char *out, size_t out_cap)
{
  if (stats == NULL) {
    return -1;
  }

  wbuf w = {0};
  if (out != NULL) {
    if (out_cap == 0) {
      return -1;
    }
    w.buf = out;
    w.cap = out_cap;
  }

  w_puts(&w, "{\"type\":\"system_stats\",\"cpu\":");
  w_printf(&w, "%.15g", stats->cpu_usage);
  w_puts(&w, ",\"memory\":{\"total\":");
  w_printf(&w, "%" PRIu64, stats->memory.total_bytes);
  w_puts(&w, ",\"used\":");
  w_printf(&w, "%" PRIu64, stats->memory.used_bytes);
  w_puts(&w, ",\"free\":");
  w_printf(&w, "%" PRIu64, stats->memory.free_bytes);
  w_puts(&w, "},\"disk\":{\"volumes\":[");

  for (size_t i = 0; i < stats->disk.volume_count; i++) {
    const disk_volume *v = &stats->disk.volumes[i];
    if (i > 0) {
      w_putc(&w, ',');
    }
    w_putc(&w, '{');
    w_puts(&w, "\"mount\":");
    w_json_string(&w, v->mount_utf8);
    w_puts(&w, ",\"total\":");
    w_printf(&w, "%" PRIu64, v->total_bytes);
    w_puts(&w, ",\"used\":");
    w_printf(&w, "%" PRIu64, v->used_bytes);
    w_puts(&w, ",\"free\":");
    w_printf(&w, "%" PRIu64, v->free_bytes);
    w_puts(&w, ",\"read\":");
    w_printf(&w, "%" PRIu64, v->bytes_read_total);
    w_puts(&w, ",\"write\":");
    w_printf(&w, "%" PRIu64, v->bytes_written_total);
    w_puts(&w, ",\"io_ok\":");
    w_puts(&w, v->io_counters_available ? "true" : "false");
    w_putc(&w, '}');
  }

  w_puts(&w, "]},\"network\":{\"interfaces\":[");

  for (size_t i = 0; i < stats->network.interface_count; i++) {
    const net_interface *nif = &stats->network.interfaces[i];
    if (i > 0) {
      w_putc(&w, ',');
    }
    w_putc(&w, '{');
    w_puts(&w, "\"index\":");
    w_printf(&w, "%lu", (unsigned long)nif->index);
    w_puts(&w, ",\"name\":");
    w_json_string(&w, nif->name_utf8);
    w_puts(&w, ",\"in\":");
    w_printf(&w, "%" PRIu64, nif->in_octets);
    w_puts(&w, ",\"out\":");
    w_printf(&w, "%" PRIu64, nif->out_octets);
    w_putc(&w, '}');
  }

  w_puts(&w, "]},\"display\":{");
  w_puts(&w, "\"valid\":");
  w_puts(&w, stats->display.valid ? "true" : "false");
  w_puts(&w, ",\"present_total\":");
  w_printf(&w, "%u", (unsigned)stats->display.present_total);
  w_puts(&w, ",\"refresh_total\":");
  w_printf(&w, "%u", (unsigned)stats->display.refresh_total);
  w_puts(&w, ",\"presents_per_sec\":");
  w_printf(&w, "%.15g", stats->display.presents_per_sec);
  w_puts(&w, ",\"sync_refreshes_per_sec\":");
  w_printf(&w, "%.15g", stats->display.sync_refreshes_per_sec);
  w_puts(&w, "},\"file_activity\":[");

  for (size_t i = 0; i < stats->file_activity.count; i++) {
    const file_hook_entry *fe = &stats->file_activity.items[i];
    if (i > 0) {
      w_putc(&w, ',');
    }
    w_putc(&w, '{');
    w_puts(&w, "\"path\":");
    w_json_string(&w, fe->path_utf8);
    w_puts(&w, ",\"api\":");
    w_json_string(&w, fe->api);
    w_putc(&w, '}');
  }

  w_puts(&w, "],\"processes\":[");

  for (size_t i = 0; i < stats->process_count; i++) {
    const process_entry *e = &stats->processes[i];
    if (i > 0) {
      w_putc(&w, ',');
    }
    w_putc(&w, '{');
    w_puts(&w, "\"pid\":");
    w_printf(&w, "%lu", (unsigned long)e->pid);
    w_puts(&w, ",\"name\":");
    w_json_string(&w, e->name);
    w_puts(&w, ",\"cpu\":");
    w_printf(&w, "%.15g", e->cpu_percent);
    w_puts(&w, ",\"memory\":");
    w_printf(&w, "%" PRIu64, e->memory_bytes);
    w_putc(&w, '}');
  }

  w_puts(&w, "]}");

  if (out != NULL) {
    if (w.len + 1 > out_cap) {
      if (out_cap > 0) {
        out[0] = '\0';
      }
      return -1;
    }
    out[w.len] = '\0';
    return (int)w.len;
  }

  return (int)w.len;
}
