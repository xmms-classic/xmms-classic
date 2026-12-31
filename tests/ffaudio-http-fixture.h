#ifndef XMMS_FFAUDIO_HTTP_FIXTURE_H
#define XMMS_FFAUDIO_HTTP_FIXTURE_H

#include <glib.h>

typedef struct FfHttpServer FfHttpServer;

typedef enum
{
	FF_HTTP_ORIGIN,
	FF_HTTP_PROXY,
} FfHttpServerMode;

typedef struct
{
	const guint8 *body;
	gsize body_len;
	gboolean tls;
	FfHttpServerMode mode;
	gboolean proxy_auth;
	gboolean ignore_range;
	gboolean icy_status;
	const char *proxy_user;
	const char *proxy_pass;
	const char *tunnel_host;
	guint tunnel_port;
	gsize stall_after;
	guint delay_ms;
	guint icy_metaint;
	const char *icy_name;
} FfHttpServerOptions;

FfHttpServer *ff_http_server_start(const FfHttpServerOptions *options,
				   GError **error);
void ff_http_server_stop(FfHttpServer *server);
guint ff_http_server_port(FfHttpServer *server);
guint ff_http_server_requests(FfHttpServer *server);
guint ff_http_server_connections(FfHttpServer *server);
gchar *ff_http_server_last_request(FfHttpServer *server);
void ff_http_server_reset(FfHttpServer *server);
gboolean ff_http_server_wait_requests(FfHttpServer *server, guint count,
				      guint timeout_ms);
gboolean ff_http_server_wait_idle(FfHttpServer *server, guint timeout_ms);

gchar *ff_test_write_tls_file(const char *contents, GError **error);
const char *ff_test_ca_pem(void);
const char *ff_test_server_cert_pem(void);
const char *ff_test_server_key_pem(void);

#endif
