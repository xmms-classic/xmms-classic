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
#include <gtk/gtk.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include "config.h"
#include "dock.h"
#include "playback_client.h"
#include "libxmms/xmmsctrl.h"

extern gboolean has_geometry;
extern GtkWidget *icon_win;

void apply_shape(GtkWidget *w, GdkPixbuf *src);
void set_window_hints(GtkWidget *w, gboolean position);
void set_class_hint(GtkWidget *w);

static WmxPlaybackClient *playback_client;
static guint64 cached_playback_id;
static gint cached_playlist_pos = -1;
static gint cached_track_len = -1;

static gboolean window_hints_set = FALSE;

int timeout_func(gpointer data)
{
	XMMS_TRACE_CALLBACK("dock.poll");
	int new_pos, pos;
	gboolean playing, running;
	gboolean subscribed;
	WmxPlaybackState playback;

	if (!window_hints_set && gtk_widget_get_mapped(window))
	{
		set_class_hint(window);
		set_class_hint(icon_win);
		set_window_hints(icon_win, TRUE);
		set_window_hints(window, has_geometry);
		window_hints_set = TRUE;
	}

	if (!playback_client)
		playback_client = wmx_playback_client_new(xmms_session);
	subscribed = wmx_playback_client_update(playback_client, 20,
						&playback) ==
		WMX_PLAYBACK_MODE_SUBSCRIBED;
	if (subscribed)
		running = TRUE;
	else
		XMMS_TRACE_WAIT("dock.ipc.is_running",
				running = xmms_remote_is_running(xmms_session));

	if (running)
	{
		if (!xmms_running)
		{
			apply_shape(icon_win, pixmap);
			apply_shape(window, pixmap);
			xmms_running = running;
			redraw_window();
		}
		if (subscribed)
		{
			if (!volslider_dragging)
			{
				int peak = playback.volume_left >
					   playback.volume_right ?
					   playback.volume_left :
					   playback.volume_right;

				new_pos = (peak * 40) / 100;
				if (new_pos < 0)
					new_pos = 0;
				if (new_pos > VOLSLIDER_HEIGHT)
					new_pos = VOLSLIDER_HEIGHT;
				if (volslider_pos != new_pos)
				{
					volslider_pos = new_pos;
					redraw_window();
				}
			}
			update_tooltip_snapshot(playback.playlist_pos,
						playback.title);
			playing = playback.playing;
		}
		else
		{
			if (!volslider_dragging)
			{
				int vl, vr;
				XMMS_TRACE_WAIT("dock.ipc.get_volume",
					xmms_remote_get_volume(xmms_session, &vl, &vr));

				new_pos = ((vl > vr ? vl : vr) * 40) / 100;

				if (new_pos < 0)
					new_pos = 0;
				if (new_pos > VOLSLIDER_HEIGHT)
					new_pos = VOLSLIDER_HEIGHT;

				if (volslider_pos != new_pos)
				{
					volslider_pos = new_pos;
					redraw_window();
				}
			}

			update_tooltip();

			XMMS_TRACE_WAIT("dock.ipc.is_playing",
					playing = xmms_remote_is_playing(xmms_session));
		}
		if (!playing && seekslider_visible)
		{
			seekslider_visible = FALSE;
			seekslider_dragging = FALSE;
			seekslider_pos = -1;
			redraw_window();
		}
		else if (playing)
		{
			int len, p;
			if (subscribed)
			{
				p = playback.playlist_pos;
				if (playback.replaced ||
				    p != cached_playlist_pos ||
				    playback.playback_id != cached_playback_id ||
				    cached_track_len < 0)
				{
					cached_playback_id =
						playback.playback_id;
					cached_playlist_pos = p;
					cached_track_len =
						xmms_remote_get_playlist_time(
							xmms_session, p);
				}
				len = cached_track_len;
			}
			else
			{
				XMMS_TRACE_WAIT("dock.ipc.get_playlist_pos",
					p = xmms_remote_get_playlist_pos(xmms_session));
				XMMS_TRACE_WAIT("dock.ipc.get_playlist_time",
					len = xmms_remote_get_playlist_time(xmms_session, p));
			}
			if (len == -1)
			{
				seekslider_visible = FALSE;
				seekslider_dragging = FALSE;
				seekslider_pos = -1;
				redraw_window();
			}
			else if (!seekslider_dragging)
			{
				seekslider_visible = TRUE;
				if (subscribed)
					pos = playback.time_ms;
				else
					XMMS_TRACE_WAIT("dock.ipc.get_output_time",
						pos = xmms_remote_get_output_time(xmms_session));
				if (len != 0)
					new_pos = (pos * SEEKSLIDER_MAX) / len;
				else
					new_pos = 0;
				if (new_pos < 0)
					new_pos = 0;
				if (new_pos > SEEKSLIDER_MAX)
					new_pos = SEEKSLIDER_MAX;
				if (seekslider_pos != new_pos)
				{
					seekslider_pos = new_pos;
					redraw_window();
				}
			}
		}
	}
	else
	{
		if (xmms_running)
		{
			if (song_title)
			{
				gtk_widget_set_tooltip_text(window_area, NULL);
				gtk_widget_set_tooltip_text(icon_area, NULL);
			}
			apply_shape(icon_win, launch_pixmap);
			apply_shape(window, launch_pixmap);
			xmms_running = FALSE;
			redraw_window();
		}
	}

	return TRUE;
}
