#ifndef WMX_FAKE_SERVER_INTERNAL_H
#define WMX_FAKE_SERVER_INTERNAL_H

#include <glib.h>
#include "../libxmms/ctrlproto.h"

typedef struct
{
	guint16 command;
	gint value;
	gchar *text;
}
WmxFakeCommand;

typedef struct
{
	guint64 revision;
	guint64 playback_id;
	guint32 time_ms;
}
WmxFakePosition;

typedef struct
{
	WmxFakeServer *server;
	gint fd;
}
WmxFakeConnection;

struct WmxFakeServer
{
	gint session;
	WmxFakeMode mode;
	gint listen_fd;
	gchar *path;
	volatile gint stop;
	GMutex lock;
	GCond cond;
	GThreadPool *pool;
	GThread *accept_thread;
	GQueue positions;
	GArray *commands;
	guint subscribe_count;
	guint ping_count;
	gint delay_command;
	gint delay_ms;
	gboolean playing;
	gint volume_left;
	gint volume_right;
	gint playlist_pos;
	gint playlist_length;
	gint track_ms;
	gint output_time;
	guint64 revision;
	guint64 position_revision;
	guint64 playback_id;
	gchar title[XMMS_CTRL_PLAYBACK_TITLE_MAX];
	guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE];
	gboolean main_win;
	gboolean pl_win;
	gint subscription_fd;
};

void wmx_fake_clear_commands_locked(WmxFakeServer *server);
void wmx_fake_record_command_locked(WmxFakeServer *server, guint16 command,
				    gint value, const gchar *text);
void wmx_fake_handle_v1(WmxFakeServer *server, gint fd,
			const ClientPktHeader *header, gpointer data,
			gsize length);
void wmx_fake_subscription_loop(WmxFakeServer *server, gint fd,
				const ClientPktHeader *first_header,
				gpointer first_data, gsize first_length);
#endif
