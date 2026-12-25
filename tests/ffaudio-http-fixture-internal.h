#ifndef XMMS_FFAUDIO_HTTP_FIXTURE_INTERNAL_H
#define XMMS_FFAUDIO_HTTP_FIXTURE_INTERNAL_H

#include "ffaudio-http-fixture.h"
#include <gio/gio.h>
#include <stdarg.h>

typedef struct
{
	FfHttpServer *server;
	gint fd;
	gboolean tls;
	GSocket *socket;
	GSocketConnection *connection;
	GIOStream *stream;
	GInputStream *input;
	GOutputStream *output;
} ServerConn;

struct FfHttpServer
{
	FfHttpServerOptions options;
	gint listen_fd;
	guint16 port;
	gint stop;
	gint requests;
	gint connections;
	gint retry_attempts;
	gint active_fd;
	GMutex lock;
	gchar *last_request;
	gchar *cert_path;
	gchar *key_path;
	GTlsCertificate *certificate;
	GThread *thread;
};


gboolean conn_write_all(ServerConn *conn, const guint8 *data, gsize size);
gboolean conn_write(ServerConn *conn, const char *text);
gboolean conn_printf(ServerConn *conn, const char *format, ...)
	G_GNUC_PRINTF(2, 3);
void wait_for_stop(FfHttpServer *server, ServerConn *conn);
void delay_ms(FfHttpServer *server, guint ms);
void serve_request(FfHttpServer *server, ServerConn *conn,
		   const char *request);

#endif
