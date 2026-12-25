#ifndef XMMS_FFMPEG_NET_I_H
#define XMMS_FFMPEG_NET_I_H

#include "net.h"
#include <gio/gio.h>

struct FfNetConn
{
	FfCancel *cancel;
	gint fd;
	gboolean fd_owned;
	gboolean tls;
	GSocket *socket;
	GSocketConnection *connection;
	GIOStream *stream;
	GTlsDatabase *database;
	GInputStream *input;
	GOutputStream *output;
};

int ff_wait_fd(int fd, gint16 events, FfCancel *cancel, gint64 deadline);
int ff_dns_resolve(const char *host, const FfHttpOptions *options,
		   FfCancel *cancel, gint64 deadline, GList **addresses);
int ff_tls_start(FfNetConn *conn, const char *host, guint port,
		 const FfHttpOptions *options, FfCancel *cancel,
		 gint64 deadline);
int ff_tls_read(FfNetConn *conn, guint8 *buffer, gsize size, FfCancel *cancel,
		gint64 deadline);
int ff_tls_write(FfNetConn *conn, const guint8 *buffer, gsize size,
		 FfCancel *cancel, gint64 deadline);

#endif
