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
#include "async_client.h"
#include "dock.h"

extern gboolean has_geometry;
extern GtkWidget *icon_win;

void apply_shape(GtkWidget *w, GdkPixbuf *src);
void set_window_hints(GtkWidget *w, gboolean position);
void set_class_hint(GtkWidget *w);

static gboolean window_hints_set = FALSE;

int timeout_func(gpointer data)
{
	XMMS_TRACE_CALLBACK("dock.poll");
	WmxClientState playback;
	WmxPlaybackState *state;
	int new_pos;
	gboolean running, playing;

	(void) data;
	if (!window_hints_set && gtk_widget_get_mapped(window))
	{
		set_class_hint(window);
		set_class_hint(icon_win);
		set_window_hints(icon_win, TRUE);
		set_window_hints(window, has_geometry);
		window_hints_set = TRUE;
	}

	if (!wmx_client)
		return TRUE;
	wmx_async_client_get_state(wmx_client, &playback);
	state = &playback.playback;
	running = playback.running;
	if (running)
	{
		if (!xmms_running)
		{
			apply_shape(icon_win, pixmap);
			apply_shape(window, pixmap);
			xmms_running = running;
			redraw_window();
		}
		if (!volslider_dragging)
		{
			int peak = state->volume_left > state->volume_right ?
				state->volume_left : state->volume_right;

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
		update_tooltip_snapshot(state->playlist_pos, state->title);
		playing = state->playing;
		if (!playing && seekslider_visible)
		{
			seekslider_visible = FALSE;
			seekslider_dragging = FALSE;
			seekslider_pos = -1;
			redraw_window();
		}
		else if (playing)
		{
			int len = playback.track_len;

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
				if (len != 0)
					new_pos = (state->time_ms *
						   SEEKSLIDER_MAX) / len;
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
	else if (xmms_running)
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
	return TRUE;
}
