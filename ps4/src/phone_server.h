#ifndef SSCU_PHONE_SERVER_H
#define SSCU_PHONE_SERVER_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Starts the local LAN HTTP server (non-blocking). Returns 1 on success. */
int phone_server_start(void);
void phone_server_stop(void);

/*
 * Polls the server. Must be called frequently from the UI loop (non-blocking).
 * Returns 1 when a link was saved (URL copied to added_source if set),
 * 3 when a pasted JSON catalog was saved (filename copied to added_source),
 * 2 when the LAN IP/URL was discovered on a retry, 0 otherwise.
 */
int phone_server_poll(char *added_source, size_t added_sz);

int phone_server_running(void);
int phone_server_port(void);
const char *phone_server_url(void);
const char *phone_server_error(void);

#ifdef __cplusplus
}
#endif

#endif
