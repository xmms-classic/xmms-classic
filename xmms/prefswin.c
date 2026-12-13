/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2003  Haavard Kvaalen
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
#include "xmms.h"
#include "libxmms/util.h"
#include "prefplugin.h"
#include "prefs_options.h"

static GtkWidget *prefswin, *prefswin_notebook, *prefswin_ok;
static PrefPluginPage *output_page, *vis_page;
static guint vis_page_index;
static PrefsOptions *options;

extern MenuRow *mainwin_menurow;

extern PButton *playlistwin_shade, *playlistwin_close, *equalizerwin_close;
extern PButton *mainwin_menubtn, *mainwin_minimize, *mainwin_shade, *mainwin_close;
extern TextBox *mainwin_info;
extern gboolean mainwin_focus, equalizerwin_focus, playlistwin_focus;

static gboolean prefswin_close(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	gtk_widget_hide(prefswin);
	return TRUE;
}

static void prefswin_toggle_wm_decorations(void)
{
	mainwin_recreate();
	equalizerwin_recreate();
	playlistwin_recreate();
	hint_set_always(cfg.always_on_top);
	hint_set_sticky(cfg.sticky);
	hint_set_skip_winlist(equalizerwin);
	hint_set_skip_winlist(playlistwin);
	gtk_window_set_transient_for(GTK_WINDOW(prefswin), GTK_WINDOW(mainwin));
}

void prefswin_apply_changes(void)
{
	gboolean show_wm_old = cfg.show_wm_decorations;

	prefs_options_write(options);
	prefplugin_page_commit(output_page);

	skinnedwin_set_scale(equalizer_sw, EQUALIZER_SCALE);

	if (cfg.dim_titlebar)
	{
		mainwin_menubtn->pb_allow_draw = mainwin_focus;
		mainwin_minimize->pb_allow_draw = mainwin_focus;
		mainwin_shade->pb_allow_draw = mainwin_focus;
		mainwin_close->pb_allow_draw = mainwin_focus;
		equalizerwin_close->pb_allow_draw = equalizerwin_focus;
		playlistwin_shade->pb_allow_draw = playlistwin_focus;
		playlistwin_close->pb_allow_draw = playlistwin_focus;
	}
	else
	{
		mainwin_menubtn->pb_allow_draw = TRUE;
		mainwin_minimize->pb_allow_draw = TRUE;
		mainwin_shade->pb_allow_draw = TRUE;
		mainwin_close->pb_allow_draw = TRUE;
		equalizerwin_close->pb_allow_draw = TRUE;
		playlistwin_shade->pb_allow_draw = TRUE;
		playlistwin_close->pb_allow_draw = TRUE;
	}

	if (cfg.get_info_on_load)
		playlist_start_get_info_scan();

	if (mainwin_info->tb_timeout_tag)
	{
		textbox_set_scroll(mainwin_info, FALSE);
		textbox_set_scroll(mainwin_info, TRUE);
	}

	if (show_wm_old != cfg.show_wm_decorations)
		prefswin_toggle_wm_decorations();

	textbox_set_xfont(mainwin_info, cfg.mainwin_use_xfont, cfg.mainwin_font);
	playlist_list_set_font(cfg.playlist_font, cfg.playlist_font_scale);
	playlistwin_update_list();
	mainwin_set_info_text();

	skinnedwin_draw(main_sw, TRUE);
	draw_playlist_window(TRUE);
	skinnedwin_draw(equalizer_sw, TRUE);

	save_config();
}

static void prefswin_ok_cb(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	prefswin_apply_changes();
	gtk_widget_hide(prefswin);
}

static void prefswin_cancel_cb(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	gtk_widget_hide(prefswin);
}

static void prefswin_apply_cb(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	prefswin_apply_changes();
}

void create_prefs_window(void)
{
	GtkWidget *vbox, *hbox, *button;
	GtkWidget *audio_vbox, *vis_box;
	PrefPluginPage *page;

	prefswin = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(prefswin), _("Preferences"));
	gtk_window_set_resizable(GTK_WINDOW(prefswin), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(prefswin), GTK_WINDOW(mainwin));
	widget_connect_close(prefswin, prefswin_close, NULL);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(prefswin), vbox);
	prefswin_notebook = gtk_notebook_new();
	xmms_box_pack_start(GTK_BOX(vbox), prefswin_notebook, TRUE, 0);

	audio_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	page = prefplugin_page_new(prefplugin_ops(PREF_PLUGIN_INPUT));
	xmms_box_pack_start(GTK_BOX(audio_vbox), prefplugin_page_widget(page),
			    TRUE, 0);
	output_page = prefplugin_page_new(prefplugin_ops(PREF_PLUGIN_OUTPUT));
	xmms_box_pack_start(GTK_BOX(audio_vbox),
			    prefplugin_page_widget(output_page), FALSE, 0);
	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook), audio_vbox,
				 gtk_label_new(_("Audio I/O Plugins")));

	page = prefplugin_page_new(prefplugin_ops(PREF_PLUGIN_EFFECT));
	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook),
				 prefplugin_page_widget(page),
				 gtk_label_new(_("Effects Plugins")));

	page = prefplugin_page_new(prefplugin_ops(PREF_PLUGIN_GENERAL));
	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook),
				 prefplugin_page_widget(page),
				 gtk_label_new(_("General Plugins")));

	vis_page = prefplugin_page_new(prefplugin_ops(PREF_PLUGIN_VIS));
	vis_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	xmms_box_pack_start(GTK_BOX(vis_box), prefplugin_page_widget(vis_page),
			    TRUE, 0);
	vis_page_index = gtk_notebook_append_page(
		GTK_NOTEBOOK(prefswin_notebook), vis_box,
		gtk_label_new(_("Visualization Plugins")));

	options = prefs_options_new();
	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook),
				 prefs_options_options_page(options),
				 gtk_label_new(_("Options")));
	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook),
				 prefs_options_fonts_page(options),
				 gtk_label_new(_("Fonts")));
	gtk_notebook_append_page(GTK_NOTEBOOK(prefswin_notebook),
				 prefs_options_title_page(options),
				 gtk_label_new(_("Title")));

	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(hbox), TRUE);
	gtk_widget_set_halign(hbox, GTK_ALIGN_END);
	xmms_box_pack_start(GTK_BOX(vbox), hbox, FALSE, 0);

	prefswin_ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(prefswin_ok, "clicked",
			 G_CALLBACK(prefswin_ok_cb), NULL);
	xmms_box_pack_start(GTK_BOX(hbox), prefswin_ok, TRUE, 0);
	button = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect(button, "clicked", G_CALLBACK(prefswin_cancel_cb), NULL);
	xmms_box_pack_start(GTK_BOX(hbox), button, TRUE, 0);
	button = gtk_button_new_with_label(_("Apply"));
	g_signal_connect(button, "clicked", G_CALLBACK(prefswin_apply_cb), NULL);
	xmms_box_pack_start(GTK_BOX(hbox), button, TRUE, 0);

	gtk_window_set_default_widget(GTK_WINDOW(prefswin), prefswin_ok);
}

void show_prefs_window(void)
{
	if (gtk_widget_get_visible(prefswin))
	{
		gtk_window_present(GTK_WINDOW(prefswin));
		return;
	}

	prefs_options_read(options);
	gtk_window_present(GTK_WINDOW(prefswin));
}

void prefswin_vplugins_rescan(void)
{
	if (vis_page)
		prefplugin_page_refresh(vis_page);
}

void prefswin_show_vis_plugins_page(void)
{
	gtk_notebook_set_current_page(GTK_NOTEBOOK(prefswin_notebook),
				      vis_page_index);
}
