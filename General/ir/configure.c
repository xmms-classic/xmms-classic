/*  IRman plugin for xmms by Charles Sielski (stray@teklabs.net) ..
 *  XMMS is Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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
 */

#include <stdlib.h>
#include "xmms/i18n.h"
#include "ir.h"

static gboolean keepConfGoing;
gboolean irconf_is_going = FALSE;
static GtkWidget *irconf_mainwin, *irconf_controlwin, *irconf_playlistwin;
static GtkWidget *dev_entry, *ircode_entry, *playlist_entry, *playlist_spin;
static GtkWidget *codelen_entry;

static gchar *ir_control[13] =
{
	N_("Play"),	N_("Stop"),	N_("Pause"),
	N_("Prev"),	N_("Next"),	N_("Vol +"),
	N_("Seek -5s"),	N_("Seek +5s"),	N_("Vol -"),
	N_("Shuffle"),	N_("Repeat"),	N_("Playlist"),
	N_("+100")
};
static gchar *ir_playlist[10] =
{
	N_("0"), N_("1"), N_("2"), N_("3"), N_("4"),
	N_("5"), N_("6"), N_("7"), N_("8"), N_("9")
};

static gchar *irbutton_to_edit;
static gint ir_was_enabled;

static void irconf_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void irconf_ok_cb(GtkWidget * w, gpointer data)
{
	ircfg.device = g_strdup(gtk_editable_get_text(GTK_EDITABLE(dev_entry)));
	ircfg.codelen = atoi(gtk_editable_get_text(GTK_EDITABLE(codelen_entry)));
	if(ircfg.codelen > IR_MAX_CODE_LEN)
	    ircfg.codelen = IR_MAX_CODE_LEN;
	if(ircfg.codelen < 0)
	    ircfg.codelen = 0;
	ir_close_port();
	ir_open_port(ircfg.device);
	irapp_save_config();
	gtk_window_destroy(GTK_WINDOW(irconf_mainwin));
}

static void irconf_cancel_cb(GtkWidget * w, gpointer data)
{
	irapp_read_config();
	gtk_window_destroy(GTK_WINDOW(irconf_mainwin));
}

static gint irconf_codeentry_routine(gpointer data)
{
	unsigned char *code;
	char *text;

	code = ir_poll_code();
	if (code)
	{
		text = ir_code_to_text(code);
		gtk_editable_set_text(GTK_EDITABLE(ircode_entry), text);
	}
	if (keepConfGoing)
		return TRUE;
	else
		return FALSE;
}

static void irconf_control_ok_cb(GtkWidget * w, gpointer data)
{
	gint i;

	keepConfGoing = FALSE;
	ir_close_port();
	if (ir_was_enabled)
		irapp_init_port(ircfg.device);
	irconf_is_going = FALSE;
	if (!strcmp(irbutton_to_edit, ir_control[0]))
		ircfg.button_play = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[1]))
		ircfg.button_stop = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[2]))
		ircfg.button_pause = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[3]))
		ircfg.button_prev = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[4]))
		ircfg.button_next = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[5]))
		ircfg.button_volup = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[6]))
		ircfg.button_seekb = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[7]))
		ircfg.button_seekf = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[8]))
		ircfg.button_voldown = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[9]))
		ircfg.button_shuffle = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[10]))
		ircfg.button_repeat = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[11]))
		ircfg.button_playlist = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else if (!strcmp(irbutton_to_edit, ir_control[12]))
		ircfg.button_plus100 = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));
	else
		for (i = 0; i < 10; i++)
			if (!strcmp(irbutton_to_edit, ir_playlist[i]))
				ircfg.button[i] = g_strdup(gtk_editable_get_text(GTK_EDITABLE(ircode_entry)));

	gtk_window_destroy(GTK_WINDOW(irconf_controlwin));
}

static void irconf_control_cancel_cb(GtkWidget * w, gpointer data)
{
	keepConfGoing = FALSE;
	ir_close_port();
	if (ir_was_enabled)
		irapp_init_port(ircfg.device);
	irconf_is_going = FALSE;
	gtk_window_destroy(GTK_WINDOW(irconf_controlwin));
}

static void irconf_control_cb(GtkWidget * w, gchar * data)
{
	GtkWidget *vbox, *frame, *table, *button, *box;
	gint i;

	if (!irconf_controlwin && !irconf_playlistwin)
	{
		char *tmp;

		keepConfGoing = TRUE;
		irbutton_to_edit = data;
		irconf_controlwin = gtk_window_new();
		g_signal_connect(irconf_controlwin, "destroy",
				 G_CALLBACK(irconf_destroyed), &irconf_controlwin);
		tmp=g_strdup_printf(_("`%s' Button Setup"),_(data));
		gtk_window_set_title(GTK_WINDOW(irconf_controlwin), tmp);
		g_free(tmp);
		gtk_window_set_resizable(GTK_WINDOW(irconf_controlwin), FALSE);

		vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
		gtk_widget_set_margin_start(vbox, 10);
		gtk_widget_set_margin_end(vbox, 10);
		gtk_widget_set_margin_top(vbox, 10);
		gtk_widget_set_margin_bottom(vbox, 10);
		gtk_window_set_child(GTK_WINDOW(irconf_controlwin), vbox);

		frame = gtk_frame_new(_("Enter code or use remote"));
		gtk_widget_set_margin_start(frame, 5);
		gtk_widget_set_margin_end(frame, 5);
		gtk_widget_set_margin_top(frame, 5);
		gtk_widget_set_margin_bottom(frame, 5);
		gtk_box_append(GTK_BOX(vbox), frame);

		table = gtk_grid_new();
		gtk_widget_set_margin_start(table, 5);
		gtk_widget_set_margin_end(table, 5);
		gtk_widget_set_margin_top(table, 5);
		gtk_widget_set_margin_bottom(table, 5);
		gtk_frame_set_child(GTK_FRAME(frame), table);
		gtk_grid_set_row_spacing(GTK_GRID(table), 2);
		gtk_grid_set_column_spacing(GTK_GRID(table), 5);

		ircode_entry = gtk_entry_new();
		gtk_grid_attach(GTK_GRID(table), ircode_entry, 0, 0, 1, 1);
		if (!strcmp(data, ir_control[0]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_play);
		else if (!strcmp(data, ir_control[1]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_stop);
		else if (!strcmp(data, ir_control[2]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_pause);
		else if (!strcmp(data, ir_control[3]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_prev);
		else if (!strcmp(data, ir_control[4]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_next);
		else if (!strcmp(data, ir_control[5]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_volup);
		else if (!strcmp(data, ir_control[6]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_seekb);
		else if (!strcmp(data, ir_control[7]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_seekf);
		else if (!strcmp(data, ir_control[8]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_voldown);
		else if (!strcmp(data, ir_control[9]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_shuffle);
		else if (!strcmp(data, ir_control[10]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_repeat);
		else if (!strcmp(data, ir_control[11]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_playlist);
		else if (!strcmp(data, ir_control[12]))
			gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button_plus100);
		else
			for (i = 0; i < 10; i++)
				if (!strcmp(data, ir_playlist[i]))
					gtk_editable_set_text(GTK_EDITABLE(ircode_entry), ircfg.button[i]);

		box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
		gtk_box_set_homogeneous(GTK_BOX(box), TRUE);
		gtk_widget_set_halign(box, GTK_ALIGN_END);
		gtk_box_append(GTK_BOX(vbox), box);

		button = gtk_button_new_with_label(_("OK"));
		g_signal_connect(button, "clicked",
				 G_CALLBACK(irconf_control_ok_cb), NULL);
		gtk_box_append(GTK_BOX(box), button);
		gtk_window_set_default_widget(GTK_WINDOW(irconf_controlwin), button);

		button = gtk_button_new_with_label(_("Cancel"));
		g_signal_connect(button, "clicked",
				 G_CALLBACK(irconf_control_cancel_cb), NULL);
		gtk_box_append(GTK_BOX(box), button);

		gtk_window_present(GTK_WINDOW(irconf_controlwin));

		if ((ir_was_enabled = ir_get_portfd()))
			ir_close_port();
		irapp_init_port(g_strdup(gtk_editable_get_text(GTK_EDITABLE(dev_entry))));
		irconf_is_going = TRUE;
		g_timeout_add(10, irconf_codeentry_routine, NULL);
	}
}

static void spin_change_cb(GtkWidget * widget, GtkSpinButton * spin)
{
	gtk_editable_set_text(GTK_EDITABLE(playlist_entry), ircfg.playlist[gtk_spin_button_get_value_as_int(spin)]);
}

static void pl_entry_change_cb(GtkWidget * widget, GtkSpinButton * spin)
{
	ircfg.playlist[gtk_spin_button_get_value_as_int(spin)] = g_strdup(gtk_editable_get_text(GTK_EDITABLE(playlist_entry)));
}

void ir_configure(void)
{
	GtkWidget *vbox, *notebook, *box, *frame, *table, *vbox2, *label,
	         *button, *label_codelen;
	GtkAdjustment *adj;
	gint i;

	irapp_read_config();
	if (!irconf_mainwin)
	{

		irconf_mainwin = gtk_window_new();
		g_signal_connect(irconf_mainwin, "destroy",
				 G_CALLBACK(irconf_destroyed), &irconf_mainwin);
		gtk_window_set_title(GTK_WINDOW(irconf_mainwin), _("XMMS Classic IRman Configuration"));
		gtk_window_set_resizable(GTK_WINDOW(irconf_mainwin), FALSE);

		vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
		gtk_widget_set_margin_start(vbox, 10);
		gtk_widget_set_margin_end(vbox, 10);
		gtk_widget_set_margin_top(vbox, 10);
		gtk_widget_set_margin_bottom(vbox, 10);
		gtk_window_set_child(GTK_WINDOW(irconf_mainwin), vbox);

		notebook = gtk_notebook_new();
		gtk_box_append(GTK_BOX(vbox), notebook);
		gtk_widget_set_vexpand(notebook, TRUE);

		box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
		gtk_widget_set_margin_start(box, 5);
		gtk_widget_set_margin_end(box, 5);
		gtk_widget_set_margin_top(box, 5);
		gtk_widget_set_margin_bottom(box, 5);

		frame = gtk_frame_new(_("Device:"));
		gtk_box_append(GTK_BOX(box), frame);

		table = gtk_grid_new();
		gtk_widget_set_margin_start(table, 5);
		gtk_widget_set_margin_end(table, 5);
		gtk_widget_set_margin_top(table, 5);
		gtk_widget_set_margin_bottom(table, 5);
		gtk_frame_set_child(GTK_FRAME(frame), table);
		gtk_grid_set_row_spacing(GTK_GRID(table), 5);
		gtk_grid_set_column_spacing(GTK_GRID(table), 5);

		label = gtk_label_new(_("Device: "));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		gtk_grid_attach(GTK_GRID(table), label, 0, 0, 1, 1);

		dev_entry = gtk_entry_new();
		gtk_editable_set_text(GTK_EDITABLE(dev_entry), ircfg.device);
		gtk_grid_attach(GTK_GRID(table), dev_entry, 1, 0, 1, 1);

                label_codelen = gtk_label_new(_("IR code length: "));
		gtk_label_set_xalign(GTK_LABEL(label_codelen), 1.0);
		gtk_grid_attach(GTK_GRID(table), label_codelen, 0, 1, 1, 1);

		codelen_entry = gtk_entry_new();
		gtk_editable_set_text(GTK_EDITABLE(codelen_entry), g_strdup_printf("%d", ircfg.codelen));
		gtk_grid_attach(GTK_GRID(table), codelen_entry, 1, 1, 1, 1);

		frame = gtk_frame_new(_("Controls:"));
		gtk_box_append(GTK_BOX(box), frame);

		vbox2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
		gtk_frame_set_child(GTK_FRAME(frame), vbox2);

		table = gtk_grid_new();
		gtk_widget_set_margin_start(table, 5);
		gtk_widget_set_margin_end(table, 5);
		gtk_widget_set_margin_top(table, 5);
		gtk_widget_set_margin_bottom(table, 5);
		gtk_grid_set_row_spacing(GTK_GRID(table), 5);
		gtk_grid_set_column_spacing(GTK_GRID(table), 5);
		gtk_grid_set_row_homogeneous(GTK_GRID(table), TRUE);
		gtk_grid_set_column_homogeneous(GTK_GRID(table), TRUE);
		gtk_box_append(GTK_BOX(vbox2), table);

		for (i = 0; i < 13; i++)
		{
			button = gtk_button_new_with_label(_(ir_control[i]));
			g_signal_connect(button, "clicked",
					 G_CALLBACK(irconf_control_cb), ir_control[i]);
			gtk_grid_attach(GTK_GRID(table), button, i % 3, i / 3, 1, 1);
		}

		table = gtk_grid_new();
		gtk_widget_set_margin_start(table, 5);
		gtk_widget_set_margin_end(table, 5);
		gtk_widget_set_margin_top(table, 5);
		gtk_widget_set_margin_bottom(table, 5);
		gtk_grid_set_row_spacing(GTK_GRID(table), 0);
		gtk_grid_set_column_spacing(GTK_GRID(table), 0);
		gtk_box_append(GTK_BOX(vbox2), table);

		for (i = 0; i < 10; i++)
		{
			button = gtk_button_new_with_label(_(ir_playlist[i]));
			g_signal_connect(button, "clicked",
					 G_CALLBACK(irconf_control_cb), ir_playlist[i]);
			gtk_grid_attach(GTK_GRID(table), button, i % 5, i / 5, 1, 1);
		}

		frame = gtk_frame_new(_("Playlists:"));
		gtk_box_append(GTK_BOX(box), frame);

		table = gtk_grid_new();
		gtk_widget_set_margin_start(table, 5);
		gtk_widget_set_margin_end(table, 5);
		gtk_widget_set_margin_top(table, 5);
		gtk_widget_set_margin_bottom(table, 5);
		gtk_frame_set_child(GTK_FRAME(frame), table);
		gtk_grid_set_row_spacing(GTK_GRID(table), 5);
		gtk_grid_set_column_spacing(GTK_GRID(table), 5);

		adj = (GtkAdjustment *) gtk_adjustment_new(0, 0, 99, 1, 5, 0);
		playlist_spin = gtk_spin_button_new(adj, 0, 0);
		gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(playlist_spin), TRUE);
		gtk_spin_button_set_update_policy(GTK_SPIN_BUTTON(playlist_spin), GTK_UPDATE_IF_VALID);
		gtk_spin_button_set_wrap(GTK_SPIN_BUTTON(playlist_spin), FALSE);
		gtk_grid_attach(GTK_GRID(table), playlist_spin, 0, 0, 1, 1);
		g_signal_connect(adj, "value_changed",
				 G_CALLBACK(spin_change_cb), (gpointer) playlist_spin);

		playlist_entry = gtk_entry_new();
		gtk_editable_set_text(GTK_EDITABLE(playlist_entry), ircfg.playlist[0]);
		g_signal_connect(playlist_entry, "changed",
				 G_CALLBACK(pl_entry_change_cb), (gpointer) playlist_spin);
		gtk_grid_attach(GTK_GRID(table), playlist_entry, 1, 0, 1, 1);

		gtk_notebook_append_page(GTK_NOTEBOOK(notebook), box, gtk_label_new(_("General")));

		box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
		gtk_box_set_homogeneous(GTK_BOX(box), TRUE);
		gtk_widget_set_halign(box, GTK_ALIGN_END);
		gtk_box_append(GTK_BOX(vbox), box);

		button = gtk_button_new_with_label(_("OK"));
		g_signal_connect(button, "clicked", G_CALLBACK(irconf_ok_cb), NULL);
		gtk_box_append(GTK_BOX(box), button);
		gtk_window_set_default_widget(GTK_WINDOW(irconf_mainwin), button);

		button = gtk_button_new_with_label(_("Cancel"));
		g_signal_connect(button, "clicked", G_CALLBACK(irconf_cancel_cb), NULL);
		gtk_box_append(GTK_BOX(box), button);

		gtk_window_present(GTK_WINDOW(irconf_mainwin));
	}
}
