#ifndef XMMS_FFMPEG_NET_H
#define XMMS_FFMPEG_NET_H

#include "input.h"
#include <glib.h>

typedef void (*FfHttpMetadataCallback)(gpointer user_data, const gchar *title);

typedef struct
{
	gint buffer_kb;
	gint prebuffer_percent;
	gboolean use_proxy;
	const char *proxy_host;
	gint proxy_port;
	gboolean proxy_use_auth;
	gboolean disable_icy_metadata;
	const char *proxy_user;
	const char *proxy_pass;
	guint timeout_ms;
	const char *ca_file;
	const char *dns_server;
	FfHttpMetadataCallback metadata_callback;
	gpointer metadata_userdata;
	const char *save_dir;
} FfHttpOptions;

typedef struct FfNetConn FfNetConn;

int ff_net_connect(const char *host, guint port, gboolean tls,
		   const FfHttpOptions *options, FfCancel *cancel,
		   gint64 deadline, FfNetConn **out);
int ff_net_start_tls(FfNetConn *conn, const char *host, guint port,
		     const FfHttpOptions *options, FfCancel *cancel,
		     gint64 deadline);
int ff_net_read(FfNetConn *conn, guint8 *buffer, gsize size, FfCancel *cancel,
		gint64 deadline);
int ff_net_write(FfNetConn *conn, const guint8 *buffer, gsize size,
		 FfCancel *cancel, gint64 deadline);
void ff_net_close(FfNetConn *conn);

#endif
