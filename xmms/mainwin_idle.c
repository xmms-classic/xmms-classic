/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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

#include "libxmms/trace_input.h"
#include "main_internal.h"
#include "mainwin_refresh.h"
#include "vis_frame.h"

#define UI_REFRESH_US \
	(MAINWIN_UI_REFRESH_INTERVAL_MS * G_TIME_SPAN_MILLISECOND)

typedef enum
{
	DISPLAY_NONE,
	DISPLAY_PLAYBACK,
	DISPLAY_COUNTDOWN
}
DisplayMode;

typedef struct
{
	DisplayMode mode;
	gint64 next_ui_due_us;
	gboolean ui_valid;
	gboolean ui_due;
	gboolean have_sample;
	gint last_sample_ms;
	gint last_length_ms;
	gint time_ms;
	gint length_ms;
	gint countdown_seconds;
}
PlayerDisplay;

static PlayerDisplay display;
static gboolean waiting;
static gint64 countdown_started_us;
static guint vis_source_id;
static gint64 (*idle_clock)(void) = g_get_monotonic_time;

static gint64 now_us(void)
{
	return idle_clock();
}

static gboolean skinned_visible(GtkWidget *window, gboolean config_visible)
{
	if (!config_visible)
		return FALSE;
	if (!window)
		return TRUE;
	return gtk_widget_get_visible(window) &&
		gtk_widget_get_mapped(window);
}

gboolean mainwin_idle_vis_consumer_visible(void)
{
	Vis *vis = active_vis;

	if (get_vis_enabled_list())
		return TRUE;
	if (cfg.vis_type == VIS_OFF)
		return FALSE;
	if (vis && !vis->vs_widget.visible)
		return FALSE;
	if (cfg.player_shaded && skinned_visible(mainwin, cfg.player_visible))
		return TRUE;
	if (vis == playlistwin_vis)
		return vis && skinned_visible(playlistwin, cfg.playlist_visible);
	if (vis == mainwin_vis)
		return vis && skinned_visible(mainwin, cfg.player_visible);
	return vis != NULL;
}

static void sync_vis_source(gboolean playing, gint time)
{
	gboolean consumer = mainwin_idle_vis_consumer_visible();
	gboolean want = playing && time >= 0 && consumer;

	vis_frame_set_inprocess_consumer(consumer);

	if (!want)
	{
		if (vis_source_id)
		{
			g_source_remove(vis_source_id);
			vis_source_id = 0;
		}
		return;
	}
	if (!vis_source_id)
		vis_source_id = g_timeout_add(MAINWIN_VIS_REFRESH_INTERVAL_MS,
					      mainwin_idle_vis_tick, NULL);
}

gboolean mainwin_idle_vis_tick(gpointer data)
{
	gint time;

	(void) data;
	if (!get_input_playing() || !mainwin_idle_vis_consumer_visible())
	{
		vis_source_id = 0;
		return G_SOURCE_REMOVE;
	}
	time = input_get_time();
	if (time < 0)
	{
		vis_source_id = 0;
		return G_SOURCE_REMOVE;
	}
	input_update_vis(time);
	return G_SOURCE_CONTINUE;
}

void mainwin_idle_reset_display(void)
{
	display.have_sample = FALSE;
	display.ui_valid = FALSE;
	display.ui_due = TRUE;
	display.next_ui_due_us = 0;
	mainwin_refresh_reset();
}

static void output_retry_clicked(GtkButton *button, gpointer data)
{
	(void) button;
	(void) data;
	playlist_play();
}

static void output_failed(void)
{
	static GtkWidget *infobox;
	OutputPlugin *active = get_active_output_plugin();
	const gchar *name = active && active->description ?
		active->description : _("selected output plugin");
	gchar *text;

	if (!infobox)
	{
		text = g_strdup_printf(
			_("The %s could not open or continue using the audio "
			  "device.\n\n"
			  "Your output selection has not been changed. Check "
			  "the device or choose another output plugin in "
			  "Preferences, then retry playback."), name);
		infobox = xmms_show_message(
			_("Couldn't open audio"), text, _("Retry"), FALSE,
			G_CALLBACK(output_retry_clicked), NULL);
		g_free(text);
		if (infobox)
			g_signal_connect(infobox, "destroy",
					 G_CALLBACK(mainwin_widget_destroyed),
					 &infobox);
	}
	else
	{
		GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(infobox));

		if (surface)
			XRaiseWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
				     GDK_SURFACE_XID(surface));
	}
}

static void refresh_ui(void)
{
	if (display.mode == DISPLAY_COUNTDOWN)
		mainwin_refresh_countdown(display.countdown_seconds);
	else if (display.mode == DISPLAY_PLAYBACK)
		mainwin_refresh_playback(display.time_ms, display.length_ms);
}

static void maybe_refresh_ui(gint64 now)
{
	if (display.mode == DISPLAY_NONE)
		return;
	if (!display.ui_valid || display.ui_due)
	{
		refresh_ui();
		display.ui_valid = TRUE;
		display.ui_due = FALSE;
		display.next_ui_due_us = now + UI_REFRESH_US;
		return;
	}
	if (now < display.next_ui_due_us)
		return;
	refresh_ui();
	do
		display.next_ui_due_us += UI_REFRESH_US;
	while (display.next_ui_due_us <= now);
}

static void update_countdown(gint64 now)
{
	gint elapsed, timeleft;

	if (!waiting)
	{
		waiting = TRUE;
		countdown_started_us = now;
		display.ui_due = TRUE;
	}
	elapsed = (gint)((now - countdown_started_us) / G_USEC_PER_SEC);
	timeleft = cfg.pause_between_songs_time - elapsed;
	if (timeleft < 0)
		timeleft = 0;
	if (display.mode != DISPLAY_COUNTDOWN ||
	    display.countdown_seconds != timeleft)
		display.ui_due = TRUE;
	display.mode = DISPLAY_COUNTDOWN;
	display.countdown_seconds = timeleft;
	if (elapsed >= cfg.pause_between_songs_time)
	{
		playlist_eof_reached();
		waiting = FALSE;
	}
}

gint idle_func(gpointer data)
{
	XMMS_TRACE_CALLBACK("player.tick");
	gint time = -1, length;
	gboolean playing = get_input_playing();
	gint64 now = now_us();

	(void) data;
	if (playing)
	{
		vis_playback_start();
		time = input_get_time();
		if (time == -1)
		{
			if (cfg.pause_between_songs)
				update_countdown(now);
			else
			{
				playlist_eof_reached();
				waiting = FALSE;
			}
			if (!cfg.pause_between_songs || !waiting)
			{
				display.mode = DISPLAY_NONE;
				mainwin_idle_reset_display();
			}
		}
		else if (time == -2)
		{
			output_report_init_failure();
			output_failed();
			mainwin_stop_pushed();
			waiting = FALSE;
			display.mode = DISPLAY_NONE;
			mainwin_idle_reset_display();
		}
		else
		{
			length = playlist_get_current_length();
			playlist_notify_playback_position(time);
			if (!display.have_sample || time < display.last_sample_ms ||
			    time - display.last_sample_ms >= 500 ||
			    length != display.last_length_ms ||
			    display.mode == DISPLAY_COUNTDOWN)
				display.ui_due = TRUE;
			display.have_sample = TRUE;
			display.last_sample_ms = time;
			display.last_length_ms = length;
			display.mode = DISPLAY_PLAYBACK;
			display.time_ms = time;
			display.length_ms = length;
			display.countdown_seconds = 0;
			waiting = FALSE;
		}
	}
	else
	{
		vis_playback_stop();
		waiting = FALSE;
		display.mode = DISPLAY_NONE;
		mainwin_idle_reset_display();
	}

	maybe_refresh_ui(now);
	sync_vis_source(playing && time >= 0, time);

	read_volume(VOLSET_UPDATE);

	if (mainwin_title_text)
	{
		pthread_mutex_lock(&title_mutex);
		mainwin_update_song_info();
		gtk_window_set_title(GTK_WINDOW(mainwin), mainwin_title_text);
		g_free(mainwin_title_text);
		mainwin_title_text = NULL;
		pthread_mutex_unlock(&title_mutex);
		playlistwin_update_list();
	}

	if (mainwin_force_redraw)
	{
		skinnedwin_draw(main_sw, TRUE);
		mainwin_force_redraw = FALSE;
	}

	return TRUE;
}

void mainwin_idle_stop(void)
{
	if (vis_source_id)
	{
		g_source_remove(vis_source_id);
		vis_source_id = 0;
	}
	vis_frame_set_inprocess_consumer(FALSE);
}

void mainwin_idle_set_clock(gint64 (*clock)(void))
{
	idle_clock = clock ? clock : g_get_monotonic_time;
	memset(&display, 0, sizeof (display));
	display.mode = DISPLAY_NONE;
	waiting = FALSE;
	countdown_started_us = 0;
	mainwin_refresh_reset();
}
