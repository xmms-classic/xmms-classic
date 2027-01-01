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

#include "main_internal.h"
#include "vis_frame.h"

static int bitrate = 0, frequency = 0, numchannels = 0;
static gboolean mainwin_info_text_locked = FALSE;

static TextBox *mainwin_rate_text, *mainwin_freq_text;
static TextBox *mainwin_stime_min, *mainwin_stime_sec;
static MonoStereo *mainwin_monostereo;
static Number *mainwin_minus_num, *mainwin_10min_num, *mainwin_min_num,
	*mainwin_10sec_num, *mainwin_sec_num;
static SButton *mainwin_about;

static void mainwin_about_button_pressed(void)
{
	prefs_client_show_about("button");
}

PButton *mainwin_menubtn, *mainwin_minimize, *mainwin_shade, *mainwin_close;
TextBox *mainwin_info;
PlayStatus *mainwin_playstatus;
Vis *mainwin_vis;
SVis *mainwin_svis;

void mainwin_view_create_titlebar(void)
{
	mainwin_menubtn = create_pbutton(&mainwin_wlist, mainwin_bg, 6, 3, 9, 9, 0, 0, 0, 9, mainwin_menubtn_cb, SKIN_TITLEBAR);
	mainwin_menubtn->pb_allow_draw = FALSE;
	mainwin_minimize = create_pbutton(&mainwin_wlist, mainwin_bg, 244, 3, 9, 9, 9, 0, 9, 9, mainwin_minimize_cb, SKIN_TITLEBAR);
	mainwin_minimize->pb_allow_draw = FALSE;
	mainwin_shade = create_pbutton(&mainwin_wlist, mainwin_bg, 254, 3, 9, 9, 0, cfg.player_shaded ? 27 : 18, 9, cfg.player_shaded ? 27 : 18, mainwin_shade_toggle, SKIN_TITLEBAR);
	mainwin_shade->pb_allow_draw = FALSE;
	mainwin_close = create_pbutton(&mainwin_wlist, mainwin_bg, 264, 3, 9, 9, 18, 0, 18, 9, mainwin_quit_cb, SKIN_TITLEBAR);
	mainwin_close->pb_allow_draw = FALSE;
}

void mainwin_view_create_display(void)
{
	mainwin_info = create_textbox(&mainwin_wlist, mainwin_bg, 112, 27, 153, 1, SKIN_TEXT);
	textbox_set_scroll(mainwin_info, cfg.autoscroll);
	textbox_set_xfont(mainwin_info, cfg.mainwin_use_xfont, cfg.mainwin_font);
	mainwin_rate_text = create_textbox(&mainwin_wlist, mainwin_bg, 111, 43, 15, 0, SKIN_TEXT);
	mainwin_freq_text = create_textbox(&mainwin_wlist, mainwin_bg, 156, 43, 10, 0, SKIN_TEXT);
}

void mainwin_view_create_body(void)
{
	mainwin_monostereo = create_monostereo(&mainwin_wlist, mainwin_bg, 212, 41, SKIN_MONOSTEREO);

	mainwin_playstatus = create_playstatus(&mainwin_wlist, mainwin_bg, 24, 28);

	mainwin_minus_num = create_number(&mainwin_wlist, mainwin_bg, 36, 26, SKIN_NUMBERS);
	hide_widget(mainwin_minus_num);
	mainwin_10min_num = create_number(&mainwin_wlist, mainwin_bg, 48, 26, SKIN_NUMBERS);
	hide_widget(mainwin_10min_num);
	mainwin_min_num = create_number(&mainwin_wlist, mainwin_bg, 60, 26, SKIN_NUMBERS);
	hide_widget(mainwin_min_num);
	mainwin_10sec_num = create_number(&mainwin_wlist, mainwin_bg, 78, 26, SKIN_NUMBERS);
	hide_widget(mainwin_10sec_num);
	mainwin_sec_num = create_number(&mainwin_wlist, mainwin_bg, 90, 26, SKIN_NUMBERS);
	hide_widget(mainwin_sec_num);

	mainwin_about = create_sbutton(&mainwin_wlist, mainwin_bg, 247, 83, 20, 25,
				       mainwin_about_button_pressed);

	mainwin_vis = create_vis(&mainwin_wlist, mainwin_bg, 24, 43, 76);
	mainwin_vis->vs_clear_cb = mainwin_restore_background;
	mainwin_svis = create_svis(&mainwin_wlist, mainwin_bg, 79, 5);
	mainwin_svis->vs_clear_cb = mainwin_restore_background;
	active_vis = mainwin_vis;
}

void mainwin_view_create_shaded_timer(void)
{
	mainwin_stime_min = create_textbox(&mainwin_wlist, mainwin_bg, 130, 4, 15, FALSE, SKIN_TEXT);
	mainwin_stime_sec = create_textbox(&mainwin_wlist, mainwin_bg, 147, 4, 10, FALSE, SKIN_TEXT);
}

void mainwin_view_init_shade(void)
{
	if (cfg.player_shaded)
	{
		hide_widget(mainwin_info);
		return;
	}

	mainwin_view_apply_shade(FALSE);
}

static void mainwin_view_set_shaded(gboolean shaded)
{
	if (shaded)
	{
		hide_widget(mainwin_info);
		show_widget(mainwin_svis);
		show_widget(mainwin_stime_min);
		show_widget(mainwin_stime_sec);
	}
	else
	{
		show_widget(mainwin_info);
		hide_widget(mainwin_svis);
		hide_widget(mainwin_stime_min);
		hide_widget(mainwin_stime_sec);
	}
}

void mainwin_view_apply_shade(gboolean shaded)
{
	mainwin_view_set_shaded(shaded);
	mainwin_controls_set_shaded(shaded);
}

gboolean mainwin_view_inside(gint x, gint y)
{
	return inside_widget(x, y, mainwin_info) ||
		inside_widget(x, y, mainwin_minus_num) ||
		inside_widget(x, y, mainwin_10min_num) ||
		inside_widget(x, y, mainwin_min_num) ||
		inside_widget(x, y, mainwin_10sec_num) ||
		inside_widget(x, y, mainwin_sec_num) ||
		inside_widget(x, y, mainwin_stime_min) ||
		inside_widget(x, y, mainwin_stime_sec) ||
		inside_widget(x, y, mainwin_vis) ||
		inside_widget(x, y, mainwin_svis);
}

gboolean mainwin_view_shaded_time_inside(gint x, gint y)
{
	return inside_widget(x, y, mainwin_stime_min) ||
		inside_widget(x, y, mainwin_stime_sec);
}

void mainwin_view_set_time_numbers(gint minus, gint ten_min, gint min,
				   gint ten_sec, gint sec)
{
	number_set_number(mainwin_minus_num, minus);
	number_set_number(mainwin_10min_num, ten_min);
	number_set_number(mainwin_min_num, min);
	number_set_number(mainwin_10sec_num, ten_sec);
	number_set_number(mainwin_sec_num, sec);
}

void mainwin_view_set_countdown_numbers(gint ten_min, gint min,
					gint ten_sec, gint sec)
{
	number_set_number(mainwin_10min_num, ten_min);
	number_set_number(mainwin_min_num, min);
	number_set_number(mainwin_10sec_num, ten_sec);
	number_set_number(mainwin_sec_num, sec);
}

void mainwin_view_set_shaded_time_text(gchar * min, gchar * sec)
{
	textbox_set_text(mainwin_stime_min, min);
	textbox_set_text(mainwin_stime_sec, sec);
}

static void mainwin_update_title_text(void)
{
	char *tmp = NULL;

	tmp = playlist_get_info_text();
	vis_frame_set_title(tmp);

	pthread_mutex_lock(&title_mutex);
	g_free(mainwin_title_text);
	if (tmp != NULL)
	{
		mainwin_title_text = g_strdup_printf("XMMS - %s", tmp);
		g_free(tmp);
	}
	else
		mainwin_title_text = g_strdup("XMMS");
	pthread_mutex_unlock(&title_mutex);
}

void mainwin_set_info_text(void)
{
	char *text;

	if (get_input_playing())
		mainwin_update_title_text();

	if (mainwin_info_text_locked)
		return;

	if ((text = input_get_info_text()) != NULL)
	{
		textbox_set_text(mainwin_info, text);
	}
	else if ((text = playlist_get_info_text()) != NULL)
	{
		textbox_set_text(mainwin_info, text);
		g_free(text);
	}
	else
	{
		text = g_strdup_printf("%s %s", XMMS_APP_NAME, VERSION);
		textbox_set_text(mainwin_info, text);
		g_free(text);
	}
}

void mainwin_lock_info_text(char *text)
{
	mainwin_info_text_locked = TRUE;
	textbox_set_text(mainwin_info, text);
}

void mainwin_release_info_text(void)
{
	mainwin_info_text_locked = FALSE;
	mainwin_set_info_text();
}

void mainwin_set_song_info(int rate, int freq, int nch)
{
	bitrate = rate;
	frequency = freq;
	numchannels = nch;
	mainwin_set_info_text();
}

void mainwin_get_song_info(int *rate, int *freq, int *nch)
{
	*rate = bitrate;
	*freq = frequency;
	*nch = numchannels;
}

void mainwin_update_song_info(void)
{
	char text[10];

	if (bitrate != -1)
	{
		int rate = bitrate / 1000;
		if (rate < 1000)
		{
			sprintf(text, "%3d", rate);
			textbox_set_text(mainwin_rate_text, text);
		}
		else
		{
			rate /= 100;
			sprintf(text, "%2dH", rate);
			textbox_set_text(mainwin_rate_text, text);
		}
	}
	else
		textbox_set_text(mainwin_rate_text, "VBR");

	sprintf(text, "%2d", frequency / 1000);
	textbox_set_text(mainwin_freq_text, text);
	monostereo_set_num_channels(mainwin_monostereo, numchannels);

	show_widget(mainwin_minus_num);
	show_widget(mainwin_10min_num);
	show_widget(mainwin_min_num);
	show_widget(mainwin_10sec_num);
	show_widget(mainwin_sec_num);
	if (!get_input_paused())
		playstatus_set_status(mainwin_playstatus, STATUS_PLAY);
	if (playlist_get_current_length() != -1)
		mainwin_controls_set_progress_visible(TRUE, cfg.player_shaded);
	else
	{
		mainwin_controls_set_progress_visible(FALSE, FALSE);
		mainwin_force_redraw = TRUE;
	}
}

void mainwin_clear_song_info(void)
{
	mainwin_idle_reset_display();
	vis_frame_set_title(NULL);
	pthread_mutex_lock(&title_mutex);
	g_free(mainwin_title_text);
	mainwin_title_text = NULL;
	pthread_mutex_unlock(&title_mutex);

	bitrate = 0;
	frequency = 0;
	numchannels = 0;

	mainwin_controls_reset_progress();
	textbox_set_text(mainwin_rate_text, "   ");
	textbox_set_text(mainwin_freq_text, "  ");
	monostereo_set_num_channels(mainwin_monostereo, 0);
	playstatus_set_status(mainwin_playstatus, STATUS_STOP);
	hide_widget(mainwin_minus_num);
	hide_widget(mainwin_10min_num);
	hide_widget(mainwin_min_num);
	hide_widget(mainwin_10sec_num);
	hide_widget(mainwin_sec_num);
	mainwin_view_set_shaded_time_text("   ", "  ");
	mainwin_controls_set_progress_visible(FALSE, FALSE);
	playlistwin_hide_timer();
	skinnedwin_draw(main_sw, TRUE);
	vis_clear(active_vis);
	gtk_window_set_title(GTK_WINDOW(mainwin), "XMMS");
}

void mainwin_disable_seekbar(void)
{
	mainwin_controls_set_progress_visible(FALSE, FALSE);
}
