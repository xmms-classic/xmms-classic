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

static GtkWidget *mainwin_jtt = NULL;
static GtkWidget *mainwin_url_window = NULL;

void mainwin_jump_to_time_cb(GtkWidget * widget, GtkWidget * entry)
{
	guint min = 0, sec = 0, params, time;
	gchar timestr[6];

	g_strlcpy(timestr, gtk_editable_get_text(GTK_EDITABLE(entry)),
		  sizeof(timestr));

	params = sscanf(timestr, "%u:%u", &min, &sec);
	if (params == 2)
		time = (min * 60) + sec;
	else if (params == 1)
		time = min;
	else
		return;

	if (playlist_get_current_length() > -1 &&
	    time <= (playlist_get_current_length() / 1000))
	{
		input_seek(time);
		gtk_window_destroy(GTK_WINDOW(mainwin_jtt));
	}
}

void mainwin_dialog_cancel_clicked(GtkWidget * button, gpointer data)
{
	gtk_window_destroy(GTK_WINDOW(data));
}

void mainwin_jump_to_time(void)
{
	GtkWidget *vbox, *frame, *vbox_inside, *hbox_new, *hbox_total;
	GtkWidget *time_entry, *label, *bbox, *jump, *cancel;
	guint len, tindex;
	gchar timestr[10];

	if (!get_input_playing())
		return;

	mainwin_jtt = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(mainwin_jtt), _("Jump to time"));
	gtk_window_set_resizable(GTK_WINDOW(mainwin_jtt), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(mainwin_jtt), GTK_WINDOW(mainwin));
	g_signal_connect(mainwin_jtt, "destroy",
			 G_CALLBACK(mainwin_widget_destroyed), &mainwin_jtt);
	widget_connect_key(mainwin_jtt, util_dialog_keypress_cb, NULL);
	gtk_widget_set_margin_start(mainwin_jtt, 10);
	gtk_widget_set_margin_end(mainwin_jtt, 10);
	gtk_widget_set_margin_top(mainwin_jtt, 10);
	gtk_widget_set_margin_bottom(mainwin_jtt, 10);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_window_set_child(GTK_WINDOW(mainwin_jtt), vbox);
	frame = gtk_frame_new(_("Jump to:"));
	gtk_box_append(GTK_BOX(vbox), frame);
	gtk_widget_set_size_request(frame, 250, -1);
	vbox_inside = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_frame_set_child(GTK_FRAME(frame), vbox_inside);

	hbox_new = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(vbox_inside), hbox_new);
	gtk_widget_set_hexpand(hbox_new, TRUE);
	time_entry = gtk_entry_new();
	gtk_box_append(GTK_BOX(hbox_new), time_entry);
	g_signal_connect(time_entry, "activate",
			 G_CALLBACK(mainwin_jump_to_time_cb), time_entry);
	gtk_widget_set_size_request(time_entry, 70, -1);
	label = gtk_label_new(_("minutes:seconds"));
	gtk_box_append(GTK_BOX(hbox_new), label);

	hbox_total = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(vbox_inside), hbox_total);
	gtk_widget_set_hexpand(hbox_total, TRUE);
	label = gtk_label_new(_("Track length:"));
	gtk_box_append(GTK_BOX(hbox_total), label);
	len = playlist_get_current_length() / 1000;
	sprintf(timestr, "%u:%2.2u", len / 60, len % 60);
	label = gtk_label_new(timestr);
	gtk_box_append(GTK_BOX(hbox_total), label);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_widget_set_hexpand(bbox, TRUE);
	gtk_box_append(GTK_BOX(vbox), bbox);
	jump = gtk_button_new_with_label(_("Jump"));
	gtk_box_append(GTK_BOX(bbox), jump);
	g_signal_connect(jump, "clicked",
			 G_CALLBACK(mainwin_jump_to_time_cb), time_entry);
	cancel = gtk_button_new_with_label(_("Cancel"));
	gtk_box_append(GTK_BOX(bbox), cancel);
	g_signal_connect(cancel, "clicked",
			 G_CALLBACK(mainwin_dialog_cancel_clicked),
			 mainwin_jtt);
	gtk_window_set_default_widget(GTK_WINDOW(mainwin_jtt), jump);

	tindex = input_get_time() / 1000;
	sprintf(timestr, "%u:%2.2u", tindex / 60, tindex % 60);
	gtk_editable_set_text(GTK_EDITABLE(time_entry), timestr);
	gtk_editable_select_region(GTK_EDITABLE(time_entry), 0, strlen(timestr));

	gtk_window_set_modal(GTK_WINDOW(mainwin_jtt), TRUE);
	gtk_widget_show(mainwin_jtt);
	gtk_widget_grab_focus(time_entry);
}

void mainwin_add_dir_handler(const gchar *dir)
{
	if (cfg.filesel_path)
		g_free(cfg.filesel_path);
	cfg.filesel_path = g_strdup(dir);
	playlist_clear();
	playlist_add_dir(dir);
	playlist_play();
}

void mainwin_show_dirbrowser(void)
{
	xmms_show_dir_browser(GTK_WINDOW(mainwin), _("Play directory"),
			      cfg.filesel_path, FALSE,
			      mainwin_add_dir_handler);
}

void mainwin_url_ok_clicked(GtkWidget * w, GtkWidget * entry)
{
	const char *raw = gtk_editable_get_text(GTK_EDITABLE(entry));
	char *text;

	if (raw && *raw)
	{
		playlist_clear();
		text = g_strdup(raw);
		g_strstrip(text);
		if (strstr(text, ":/") == NULL && text[0] != '/')
		{
			char *temp = g_strconcat("http://", text, NULL);
			playlist_add_url_string(temp);
			g_free(temp);
		}
		else
			playlist_add_url_string(text);
		playlist_play();
		g_free(text);
	}
	gtk_window_destroy(GTK_WINDOW(mainwin_url_window));
}

void mainwin_url_enqueue_clicked(GtkWidget * w, GtkWidget * entry)
{
	const char *text;

	text = gtk_editable_get_text(GTK_EDITABLE(entry));
	if (text && *text)
		playlist_add_url_string(text);
	gtk_window_destroy(GTK_WINDOW(mainwin_url_window));
}

void mainwin_show_add_url_window(void)
{
	if (mainwin_url_window)
		return;

	mainwin_url_window =
		util_create_add_url_window(_("Enter location to play:"),
					   mainwin_url_ok_clicked,
					   mainwin_url_enqueue_clicked);
	gtk_window_set_transient_for(GTK_WINDOW(mainwin_url_window),
				     GTK_WINDOW(mainwin));
	g_signal_connect(mainwin_url_window, "destroy",
			 G_CALLBACK(mainwin_widget_destroyed),
			 &mainwin_url_window);
	widget_connect_key(mainwin_url_window, util_dialog_keypress_cb, NULL);
	gtk_widget_show(mainwin_url_window);
}
