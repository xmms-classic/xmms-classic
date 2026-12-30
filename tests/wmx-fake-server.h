#ifndef WMX_FAKE_SERVER_H
#define WMX_FAKE_SERVER_H

#include <glib.h>

typedef enum
{
	WMX_FAKE_SUBSCRIBED,
	WMX_FAKE_LEGACY
}
WmxFakeMode;

typedef struct WmxFakeServer WmxFakeServer;

WmxFakeServer *wmx_fake_server_new(gint session, WmxFakeMode mode);
void wmx_fake_server_start(WmxFakeServer *server);
void wmx_fake_server_stop(WmxFakeServer *server);
void wmx_fake_server_free(WmxFakeServer *server);
void wmx_fake_server_set_delay(WmxFakeServer *server, gint command,
			       gint delay_ms);
void wmx_fake_server_set_playing(WmxFakeServer *server, gboolean playing);
void wmx_fake_server_set_volume(WmxFakeServer *server, gint left, gint right);
void wmx_fake_server_set_output_time(WmxFakeServer *server, gint time_ms);
void wmx_fake_server_set_playlist(WmxFakeServer *server, gint pos,
				  gint length, gint track_ms);
void wmx_fake_server_set_title(WmxFakeServer *server, const gchar *title);
void wmx_fake_server_reset_commands(WmxFakeServer *server);
void wmx_fake_server_push_position(WmxFakeServer *server, guint32 time_ms);
guint wmx_fake_server_subscribe_count(WmxFakeServer *server);
guint wmx_fake_server_command_count(WmxFakeServer *server);
guint wmx_fake_server_count(WmxFakeServer *server, guint16 command);
gboolean wmx_fake_server_command_at(WmxFakeServer *server, guint index,
				    guint16 *command, gint *value,
				    gchar **text);
gint wmx_fake_server_last_volume(WmxFakeServer *server);
gint wmx_fake_server_output_time(WmxFakeServer *server);
gint wmx_fake_server_ping_count(WmxFakeServer *server);
#endif
