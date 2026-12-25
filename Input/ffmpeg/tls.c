#include "net.h"
#include "net_i.h"

#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <gio/gio.h>
#include <libavutil/error.h>

typedef struct
{
	FfNetConn *conn;
	FfCancel *cancel;
	gint64 deadline;
	GCancellable *cancellable;
	GMainContext *context;
	GMainLoop *loop;
	GSource *timer;
	gboolean cancelled;
	gboolean timed_out;
	gboolean ok;
	gssize result;
	GError *error;
} TlsWait;

static void tls_wait_done(TlsWait *wait)
{
	g_main_loop_quit(wait->loop);
}

static gboolean tls_wait_tick(gpointer data)
{
	TlsWait *wait = data;

	if (wait->cancelled || wait->timed_out)
		return G_SOURCE_CONTINUE;
	if (ff_interrupted(wait->cancel))
		wait->cancelled = TRUE;
	else if (g_get_monotonic_time() >= wait->deadline)
		wait->timed_out = TRUE;
	if (wait->cancelled || wait->timed_out)
	{
		g_cancellable_cancel(wait->cancellable);
		if (wait->conn->fd >= 0)
			shutdown(wait->conn->fd, SHUT_RDWR);
	}
	return G_SOURCE_CONTINUE;
}

static void tls_wait_start(TlsWait *wait, FfNetConn *conn, FfCancel *cancel,
			   gint64 deadline)
{
	memset(wait, 0, sizeof *wait);
	wait->conn = conn;
	wait->cancel = cancel;
	wait->deadline = deadline;
	wait->cancellable = g_cancellable_new();
	wait->context = g_main_context_new();
	g_main_context_push_thread_default(wait->context);
	wait->loop = g_main_loop_new(wait->context, FALSE);
	wait->timer = g_timeout_source_new(10);
	g_source_set_callback(wait->timer, tls_wait_tick, wait, NULL);
	g_source_attach(wait->timer, wait->context);
}

static int tls_error_code(const GError *error)
{
	if (error && error->domain == G_TLS_ERROR &&
	    error->code == G_TLS_ERROR_BAD_CERTIFICATE)
		return AVERROR(EACCES);
	return AVERROR(EIO);
}

static int tls_wait_finish(TlsWait *wait)
{
	g_main_loop_run(wait->loop);
	g_source_destroy(wait->timer);
	g_source_unref(wait->timer);
	g_main_context_pop_thread_default(wait->context);
	g_main_loop_unref(wait->loop);
	g_main_context_unref(wait->context);
	g_clear_object(&wait->cancellable);
	int ret;

	if (wait->cancelled || ff_interrupted(wait->cancel))
		ret = AVERROR_EXIT;
	else if (wait->timed_out)
		ret = AVERROR(ETIMEDOUT);
	else if (wait->error)
		ret = tls_error_code(wait->error);
	else
		ret = 0;
	g_clear_error(&wait->error);
	return ret;
}

static void handshake_cb(GObject *source, GAsyncResult *result, gpointer data)
{
	TlsWait *wait = data;

	wait->ok = g_tls_connection_handshake_finish(
		G_TLS_CONNECTION(source), result, &wait->error);
	tls_wait_done(wait);
}

static void read_cb(GObject *source, GAsyncResult *result, gpointer data)
{
	TlsWait *wait = data;

	wait->result = g_input_stream_read_finish(G_INPUT_STREAM(source), result,
						  &wait->error);
	tls_wait_done(wait);
}

static void write_cb(GObject *source, GAsyncResult *result, gpointer data)
{
	TlsWait *wait = data;

	wait->result = g_output_stream_write_finish(G_OUTPUT_STREAM(source),
						    result, &wait->error);
	tls_wait_done(wait);
}

static int tls_handshake(FfNetConn *conn, FfCancel *cancel, gint64 deadline)
{
	TlsWait wait;

	tls_wait_start(&wait, conn, cancel, deadline);
	g_tls_connection_handshake_async(G_TLS_CONNECTION(conn->stream),
					 G_PRIORITY_DEFAULT, wait.cancellable,
					 handshake_cb, &wait);
	int ret = tls_wait_finish(&wait);

	return ret < 0 ? ret : (wait.ok ? 0 : AVERROR(EIO));
}

int ff_tls_read(FfNetConn *conn, guint8 *buffer, gsize size,
		    FfCancel *cancel, gint64 deadline)
{
	TlsWait wait;

	tls_wait_start(&wait, conn, cancel, deadline);
	g_input_stream_read_async(conn->input, buffer, size,
				  G_PRIORITY_DEFAULT, wait.cancellable, read_cb,
				  &wait);
	int ret = tls_wait_finish(&wait);

	if (ret < 0)
		return ret;
	if (wait.result < 0)
		return AVERROR(EIO);
	return (int) wait.result;
}

int ff_tls_write(FfNetConn *conn, const guint8 *buffer, gsize size,
		     FfCancel *cancel, gint64 deadline)
{
	TlsWait wait;

	tls_wait_start(&wait, conn, cancel, deadline);
	g_output_stream_write_async(conn->output, buffer, size,
				    G_PRIORITY_DEFAULT, wait.cancellable,
				    write_cb, &wait);
	int ret = tls_wait_finish(&wait);

	if (ret < 0)
		return ret;
	if (wait.result <= 0)
		return AVERROR(EIO);
	return (int) wait.result;
}

int ff_tls_start(FfNetConn *conn, const char *host, guint port,
		 const FfHttpOptions *options, FfCancel *cancel,
		 gint64 deadline)
{
	GError *error = NULL;
	GSocket *socket = g_socket_new_from_fd(conn->fd, &error);

	if (!socket)
	{
		int saved = errno;
		g_clear_error(&error);
		close(conn->fd);
		conn->fd = -1;
		return AVERROR(saved ? saved : EIO);
	}
	conn->socket = socket;
	conn->fd_owned = FALSE;
	conn->fd = g_socket_get_fd(socket);
	g_socket_set_blocking(socket, TRUE);
	conn->connection = g_socket_connection_factory_create_connection(socket);
	GSocketConnectable *identity = G_SOCKET_CONNECTABLE(
		g_network_address_new(host, (guint16) port));
	GIOStream *stream = g_tls_client_connection_new(
		G_IO_STREAM(conn->connection), identity, &error);

	g_object_unref(identity);
	if (!stream)
	{
		int ret = tls_error_code(error);

		g_clear_error(&error);
		return ret;
	}
	conn->stream = stream;
	conn->tls = TRUE;
	conn->input = g_io_stream_get_input_stream(stream);
	conn->output = g_io_stream_get_output_stream(stream);
	g_tls_client_connection_set_validation_flags(
		G_TLS_CLIENT_CONNECTION(stream), G_TLS_CERTIFICATE_VALIDATE_ALL);
	const gchar *ca = options->ca_file && *options->ca_file ?
		options->ca_file : g_getenv("SSL_CERT_FILE");

	if (ca && *ca)
	{
		conn->database = g_tls_file_database_new(ca, &error);
		if (!conn->database)
		{
			g_clear_error(&error);
			return AVERROR(EACCES);
		}
		g_tls_connection_set_database(G_TLS_CONNECTION(stream),
					      conn->database);
	}
	return tls_handshake(conn, cancel, deadline);
}

