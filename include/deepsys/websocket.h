#ifndef DEEPSYS_WEBSOCKET_H
#define DEEPSYS_WEBSOCKET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * Optional: serve the React production build (e.g. frontend/dist) as HTTP static files.
 * Must contain index.html. Pass NULL or "" to clear. Call before deepsys_ws_listen().
 */
bool deepsys_ws_set_web_root(const char *utf8_dir);

/**
 * Start HTTP + WebSocket on 0.0.0.0:port. WebSocket path is /ws (ws://host:port/ws).
 * Without set_web_root: GET / returns a short help page; with set_web_root: SPA + assets.
 */
bool deepsys_ws_listen(uint16_t port);

/** Process sockets; call from the main thread often (e.g. every 50ms). */
void deepsys_ws_poll(int timeout_ms);

/** Pump the event loop until approximately ms milliseconds have passed (from boot time). */
void deepsys_ws_wait_ms(unsigned ms);

/** Send a text frame to every open WebSocket client. */
void deepsys_ws_broadcast_json(const char *json, size_t len);

void deepsys_ws_shutdown(void);

#endif
