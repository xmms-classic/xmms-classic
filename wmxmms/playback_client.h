/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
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
