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

gint idle_func(gpointer data)
{
	XMMS_TRACE_CALLBACK("player.tick");
	gint time, t, length;
	gchar stime_prefix;
	static gboolean waiting = FALSE;
	static gint count = 0;

	static GTimer *pause_timer = NULL;

	if (get_input_playing())
	{
		vis_playback_start();
		time = input_get_time();
		if (time == -1)
		{
			if(cfg.pause_between_songs)
			{
				gint timeleft;
				if(!waiting)
				{
					if(!pause_timer)
						pause_timer = g_timer_new();
					else
						g_timer_reset(pause_timer);
					waiting = TRUE;
				}
				timeleft = cfg.pause_between_songs_time -
					(gint)g_timer_elapsed(pause_timer, NULL);
				mainwin_view_set_countdown_numbers(timeleft / 600,
								   (timeleft / 60) % 10,
								   (timeleft / 10) % 6,
								   timeleft % 10);
				if (!mainwin_controls_shaded_progress_pressed())
				{
					char min[3], sec[3];

					sprintf(min,"%2.2d", timeleft / 60);
					sprintf(sec,"%2.2d", timeleft % 60);
					mainwin_view_set_shaded_time_text(min, sec);
				}

				playlistwin_set_time(timeleft*1000, 0, TIMER_ELAPSED);
			}

			if(!cfg.pause_between_songs ||
			   g_timer_elapsed(pause_timer,NULL) >=
			   cfg.pause_between_songs_time)
			{
				playlist_eof_reached();
				waiting = FALSE;
			}
		}
		else if (time == -2)
		{
			output_report_init_failure();
			output_failed();
			mainwin_stop_pushed();
		}
		else
		{
			gint minus = 10, ten_min, min, ten_sec, sec;

			length = playlist_get_current_length();
			playlist_notify_playback_position(time);
			playlistwin_set_time(time, length, cfg.timer_mode);
			input_update_vis(time);

			if (cfg.timer_mode == TIMER_REMAINING)
			{
				if (length != -1)
				{
					minus = 11;
					t = length - time;
					stime_prefix = '-';
				}
				else
				{
					t = time;
					stime_prefix = ' ';
				}
			}
			else
			{
				t = time;
				stime_prefix = ' ';
			}
			t /= 1000;

			if (!cfg.timer_minutes_only)
			{
				if (t >= 100 * 60)
					t /= 60;
				ten_min = t / 600;
				min = (t / 60) % 10;
				ten_sec = (t / 10) % 6;
				sec = t % 10;
			}
			else
			{
				if ( ((t/(100*60)) % 10) > 0 )
					minus = (t / (100 * 60)) % 10;
				ten_min = (t / (10 * 60)) % 10;
				min = (t / 60) % 10;
				ten_sec = (t / 10) % 6;
				sec = t % 10;
			}
			mainwin_view_set_time_numbers(minus, ten_min, min, ten_sec, sec);

			if (!mainwin_controls_shaded_progress_pressed())
			{
				gchar tmin[16], tsec[16];

				sprintf(tmin, "%c%2.2d", stime_prefix, t / 60);
				sprintf(tsec, "%2.2d", t % 60);
				mainwin_view_set_shaded_time_text(tmin, tsec);
			}

			time /= 1000;
			length /= 1000;
			if (length > 0)
			{
				if (time > length)
					mainwin_controls_set_progress(219, 13);
				else
					mainwin_controls_set_progress((time * 219) / length,
								      ((time * 12) / length) + 1);
			}
			else
				mainwin_controls_set_progress(0, 1);
		}

		if(time != -1)
			waiting = FALSE;
	}
	else
	{
		vis_playback_stop();
	}


	if (!count)
	{
		read_volume(VOLSET_UPDATE);
		count = 10;
	}
	else
		count--;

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
