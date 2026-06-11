#ifdef _MSC_VER
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#endif

#include "deepsys/websocket.h"

#include "mongoose.h"
#include <stdio.h>
#include <string.h>

#include <windows.h>

enum { web_root_max = 512 };

static struct mg_mgr s_mgr;
static bool s_mgr_inited;
static char s_web_root[web_root_max];

static bool file_exists_a(const char *path)
{
  const DWORD a = GetFileAttributesA(path);
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static bool dir_exists_a(const char *path)
{
  const DWORD a = GetFileAttributesA(path);
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static void normalize_web_root(char *dst, size_t dst_len, const char *src)
{
  size_t j = 0;
  for (size_t i = 0; src[i] != '\0' && j + 1 < dst_len; i++) {
    dst[j++] = src[i] == '\\' ? '/' : src[i];
  }
  dst[j] = '\0';
}

bool deepsys_ws_set_web_root(const char *utf8_dir)
{
  s_web_root[0] = '\0';
  if (utf8_dir == NULL || utf8_dir[0] == '\0') {
    return true;
  }

  if (!dir_exists_a(utf8_dir)) {
    return false;
  }

  char index_path[1024];
  (void)snprintf(index_path, sizeof(index_path), "%s/index.html", utf8_dir);
  if (!file_exists_a(index_path)) {
    (void)snprintf(index_path, sizeof(index_path), "%s\\index.html", utf8_dir);
    if (!file_exists_a(index_path)) {
      return false;
    }
  }

  normalize_web_root(s_web_root, sizeof(s_web_root), utf8_dir);
  return true;
}

static void http_handler(struct mg_connection *c, int ev, void *ev_data)
{
  if (ev == MG_EV_HTTP_MSG) {
    struct mg_http_message *hm = (struct mg_http_message *)ev_data;

    if (mg_match(hm->uri, mg_str("/ws"), NULL)) {
      mg_ws_upgrade(c, hm, NULL);
      return;
    }

    if (s_web_root[0] != '\0') {
      struct mg_http_serve_opts opts = {0};
      opts.root_dir = s_web_root;
      opts.page404 = "index.html";
      mg_http_serve_dir(c, hm, &opts);
      return;
    }

    if (mg_match(hm->uri, mg_str("/"), NULL)) {
      mg_http_reply(c, 200,
                    "Content-Type: text/html; charset=utf-8\r\n"
                    "Connection: close\r\n",
                    "<!doctype html><meta charset=\"utf-8\"><title>DeepSys</title>"
                    "<p>WebSocket: <code>/ws</code>. Build the dashboard with "
                    "<code>npm run build</code> in <code>frontend/</code>, then set "
                    "<code>DEEPSYS_WEB_ROOT</code> to <code>frontend/dist</code> "
                    "or run from the repo root so <code>frontend/dist</code> is detected.</p>");
      return;
    }

    mg_http_reply(c, 404, "Content-Type: text/plain\r\n", "not found\n");
  }
}

bool deepsys_ws_listen(uint16_t port)
{
  if (s_mgr_inited) {
    return false;
  }

  mg_mgr_init(&s_mgr);

  char url[64];
  (void)snprintf(url, sizeof(url), "http://0.0.0.0:%u", (unsigned)port);

  if (mg_http_listen(&s_mgr, url, http_handler, NULL) == NULL) {
    mg_mgr_free(&s_mgr);
    return false;
  }

  s_mgr_inited = true;
  return true;
}

void deepsys_ws_poll(int timeout_ms)
{
  if (!s_mgr_inited) {
    return;
  }
  if (timeout_ms < 0) {
    timeout_ms = 0;
  }
  mg_mgr_poll(&s_mgr, timeout_ms);
}

void deepsys_ws_wait_ms(unsigned ms)
{
  if (!s_mgr_inited || ms == 0) {
    return;
  }

  const uint64_t end = mg_millis() + (uint64_t)ms;
  for (;;) {
    const uint64_t now = mg_millis();
    if (now >= end) {
      break;
    }
    unsigned slice = 50;
    const uint64_t left = end - now;
    if (left < (uint64_t)slice) {
      slice = (unsigned)left;
    }
    if (slice == 0) {
      slice = 1;
    }
    mg_mgr_poll(&s_mgr, (int)slice);
  }
}

void deepsys_ws_broadcast_json(const char *json, size_t len)
{
  if (!s_mgr_inited || json == NULL) {
    return;
  }

  const size_t n = len > 0 ? len : strlen(json);
  if (n == 0) {
    return;
  }

  for (struct mg_connection *c = s_mgr.conns; c != NULL; c = c->next) {
    if (c->is_websocket) {
      (void)mg_ws_send(c, json, n, WEBSOCKET_OP_TEXT);
    }
  }
}

void deepsys_ws_shutdown(void)
{
  if (!s_mgr_inited) {
    return;
  }
  mg_mgr_free(&s_mgr);
  s_mgr_inited = false;
  s_web_root[0] = '\0';
}
