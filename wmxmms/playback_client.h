#ifndef WMXMMS_PLAYBACK_CLIENT_H
#define WMXMMS_PLAYBACK_CLIENT_H

#include <glib.h>

#include "libxmms/ctrlproto.h"

typedef enum
{
	WMX_PLAYBACK_MODE_FALLBACK = 0,
	WMX_PLAYBACK_MODE_SUBSCRIBED
}
WmxPlaybackMode;

typedef struct
{
	gboolean playing;
	gboolean paused;
	gint volume_left;
	gint volume_right;
	gint playlist_pos;
	gint playlist_length;
	gint time_ms;
	guint64 playback_id;
	guint64 generation;
	gchar title[XMMS_CTRL_PLAYBACK_TITLE_MAX];
	gboolean replaced;
	gboolean shutdown;
}
WmxPlaybackState;

typedef struct WmxPlaybackClient WmxPlaybackClient;

WmxPlaybackClient *wmx_playback_client_new(gint session);
void wmx_playback_client_free(WmxPlaybackClient *client);
WmxPlaybackMode wmx_playback_client_update(WmxPlaybackClient *client,
					   gint timeout_ms,
					   WmxPlaybackState *state);

#endif
