/*  Joystick plugin for xmms by Tim Ferguson (timf@dgs.monash.edu.au
 *                                  http://www.dgs.monash.edu.au/~timf/) ...
 *  14/12/2000 - patched to allow 5 or more buttons to be used (Justin Wake <justin@globalsoft.com.au>)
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
#include "xmms/i18n.h"
#include "joy.h"

static GtkWidget *joyconf_mainwin;
static GtkWidget *dev_entry1, *dev_entry2, *sens_entry, **joy_menus;

#define num_menu_txt		14
static char *menu_txt[] =
{
	N_("Play/Pause"), N_("Stop"), N_("Next Track"), N_("Prev Track"),
	N_("Fwd 5 tracks"), N_("Back 5 tracks"), N_("Volume Up"),
	N_("Volume Down"), N_("Forward 5s"), N_("Rewind 5s"), N_("Shuffle"),
	N_("Repeat"), N_("Alternate"), N_("Nothing")
};

static gint joyconf_selected(GtkWidget * dropdown)
{
	guint position = gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown));

	return (position < num_menu_txt) ? (gint) position : 0;
}

static void set_joy_config(void)
{
	int i;
	joy_cfg.sens = atoi(gtk_editable_get_text(GTK_EDITABLE(sens_entry)));
	joy_cfg.up = joyconf_selected(joy_menus[0]);
	joy_cfg.down = joyconf_selected(joy_menus[1]);
	joy_cfg.left = joyconf_selected(joy_menus[2]);
	joy_cfg.right = joyconf_selected(joy_menus[3]);
	joy_cfg.alt_up = joyconf_selected(joy_menus[4]);
	joy_cfg.alt_down = joyconf_selected(joy_menus[5]);
	joy_cfg.alt_left = joyconf_selected(joy_menus[6]);
	joy_cfg.alt_right = joyconf_selected(joy_menus[7]);

	for (i = 0; i < joy_cfg.num_buttons; i++) {
		joy_cfg.button_cmd[i] = joyconf_selected(joy_menus[8+i]);
	}
}

static void joyconf_ok_cb(GtkWidget * w, gpointer data)
{
	set_joy_config();
	joy_cfg.device_1 = g_strdup(gtk_editable_get_text(GTK_EDITABLE(dev_entry1)));
	joy_cfg.device_2 = g_strdup(gtk_editable_get_text(GTK_EDITABLE(dev_entry2)));
	joyapp_save_config();
	g_free(joy_menus);
	gtk_window_destroy(GTK_WINDOW(joyconf_mainwin));
}

static void joyconf_cancel_cb(GtkWidget * w, gpointer data)
{
	joyapp_read_config();
	joyapp_read_buttoncmd();
	g_free(joy_menus);
	gtk_window_destroy(GTK_WINDOW(joyconf_mainwin));
}

static void joyconf_apply_cb(GtkWidget * w, gpointer data)
{
	set_joy_config();
}

static void joyconf_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static GtkWidget *joyconf_new_dropdown(gint history)
{
	GtkStringList *strings;
	GtkWidget *dropdown;
	int i;

	strings = gtk_string_list_new(NULL);
	for (i = 0; i < num_menu_txt; i++)
		gtk_string_list_append(strings, _(menu_txt[i]));

	dropdown = gtk_drop_down_new(NULL, NULL);
	gtk_drop_down_set_model(GTK_DROP_DOWN(dropdown), G_LIST_MODEL(strings));
	g_object_unref(strings);
	if (history >= 0 && history < num_menu_txt)
		gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown), history);
	gtk_widget_set_size_request(dropdown, 120, -1);

	return dropdown;
}

void joy_configure(void)
{
	static const guint dir_rows[4] = {0, 2, 1, 1};
	static const guint dir_columns[4] = {1, 1, 0, 2};
	static gint hist_val[8];
	GtkWidget *vbox, *vbox2, *hbox, *box, *box2, *frame, *table, *label, *button;
	GtkWidget *dir_pack, *blist;
	int i, j;
	char buf[20];

	joyapp_read_config();

	if (!joyconf_mainwin)
	{
		joyconf_mainwin = gtk_window_new();
		g_signal_connect(joyconf_mainwin, "destroy",
				 G_CALLBACK(joyconf_destroyed), &joyconf_mainwin);
		gtk_window_set_title(GTK_WINDOW(joyconf_mainwin), _("XMMS Classic Joystick Configuration"));
		gtk_window_set_resizable(GTK_WINDOW(joyconf_mainwin), FALSE);

		hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		gtk_widget_set_margin_start(hbox, 10);
		gtk_widget_set_margin_end(hbox, 10);
		gtk_widget_set_margin_top(hbox, 10);
		gtk_widget_set_margin_bottom(hbox, 10);
		gtk_window_set_child(GTK_WINDOW(joyconf_mainwin), hbox);

		vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
		gtk_box_append(GTK_BOX(hbox), vbox);

        vbox2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
        gtk_box_append(GTK_BOX(hbox), vbox2);

		box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
		gtk_widget_set_margin_start(box, 5);
		gtk_widget_set_margin_end(box, 5);
		gtk_widget_set_margin_top(box, 5);
		gtk_widget_set_margin_bottom(box, 5);
		gtk_box_append(GTK_BOX(vbox), box);
		gtk_widget_set_vexpand(box, TRUE);
		gtk_widget_set_hexpand(box, TRUE);

        box2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
        gtk_widget_set_margin_start(box2, 5);
        gtk_widget_set_margin_end(box2, 5);
        gtk_widget_set_margin_top(box2, 5);
        gtk_widget_set_margin_bottom(box2, 5);
        gtk_box_append(GTK_BOX(vbox2), box2);
        gtk_widget_set_vexpand(box2, TRUE);
        gtk_widget_set_hexpand(box2, TRUE);

		frame = gtk_frame_new(_("Devices:"));
		gtk_box_append(GTK_BOX(box), frame);

		table = gtk_grid_new();
		gtk_widget_set_margin_start(table, 5);
		gtk_widget_set_margin_end(table, 5);
		gtk_widget_set_margin_top(table, 5);
		gtk_widget_set_margin_bottom(table, 5);
		gtk_frame_set_child(GTK_FRAME(frame), table);
		gtk_grid_set_row_spacing(GTK_GRID(table), 5);
		gtk_grid_set_column_spacing(GTK_GRID(table), 5);

		label = gtk_label_new(_("Joystick 1:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		gtk_grid_attach(GTK_GRID(table), label, 0, 0, 1, 1);

		dev_entry1 = gtk_entry_new();
		gtk_widget_set_size_request(dev_entry1, 100, -1);
		gtk_editable_set_text(GTK_EDITABLE(dev_entry1), joy_cfg.device_1);
		gtk_grid_attach(GTK_GRID(table), dev_entry1, 1, 0, 1, 1);

		label = gtk_label_new(_("Joystick 2:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		gtk_grid_attach(GTK_GRID(table), label, 0, 1, 1, 1);

		dev_entry2 = gtk_entry_new();
		gtk_widget_set_size_request(dev_entry2, 100, -1);
		gtk_editable_set_text(GTK_EDITABLE(dev_entry2), joy_cfg.device_2);
		gtk_grid_attach(GTK_GRID(table), dev_entry2, 1, 1, 1, 1);

		label = gtk_label_new(_("Sensitivity (10-32767):"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		gtk_grid_attach(GTK_GRID(table), label, 0, 2, 1, 1);

		sens_entry = gtk_entry_new();
		gtk_widget_set_size_request(sens_entry, 100, -1);
		sprintf(buf, "%d", joy_cfg.sens);
		gtk_editable_set_text(GTK_EDITABLE(sens_entry), buf);
		gtk_grid_attach(GTK_GRID(table), sens_entry, 1, 2, 1, 1);


		hist_val[0] = joy_cfg.up;
		hist_val[1] = joy_cfg.down;
		hist_val[2] = joy_cfg.left;
		hist_val[3] = joy_cfg.right;
		hist_val[4] = joy_cfg.alt_up;
		hist_val[5] = joy_cfg.alt_down;
		hist_val[6] = joy_cfg.alt_left;
		hist_val[7] = joy_cfg.alt_right;

		joy_menus = g_malloc(sizeof(GtkWidget *) * (8 + joy_cfg.num_buttons));
		for (j = 0; j < (8 + joy_cfg.num_buttons); j++)
		{
			joy_menus[j] = joyconf_new_dropdown(j < 8 ?
							    hist_val[j] :
							    joy_cfg.button_cmd[j - 8]);
		}

		frame = gtk_frame_new(_("Directionals:"));
		gtk_box_append(GTK_BOX(box), frame);
		dir_pack = gtk_grid_new();
		gtk_widget_set_margin_start(dir_pack, 5);
		gtk_widget_set_margin_end(dir_pack, 5);
		gtk_widget_set_margin_top(dir_pack, 5);
		gtk_widget_set_margin_bottom(dir_pack, 5);
		gtk_grid_set_row_spacing(GTK_GRID(dir_pack), 5);
		gtk_grid_set_column_spacing(GTK_GRID(dir_pack), 5);
		gtk_frame_set_child(GTK_FRAME(frame), dir_pack);

		for (i = 0; i < 4; i++)
		{
			blist = joy_menus[i];
			gtk_grid_attach(GTK_GRID(dir_pack), blist,
					dir_columns[i], dir_rows[i], 1, 1);
		}


		frame = gtk_frame_new(_("Directionals (alternate):"));
		gtk_box_append(GTK_BOX(box), frame);
		dir_pack = gtk_grid_new();
		gtk_widget_set_margin_start(dir_pack, 5);
		gtk_widget_set_margin_end(dir_pack, 5);
		gtk_widget_set_margin_top(dir_pack, 5);
		gtk_widget_set_margin_bottom(dir_pack, 5);
		gtk_grid_set_row_spacing(GTK_GRID(dir_pack), 5);
		gtk_grid_set_column_spacing(GTK_GRID(dir_pack), 5);
		gtk_frame_set_child(GTK_FRAME(frame), dir_pack);

		for (i = 0; i < 4; i++)
		{
			blist = joy_menus[4 + i];
			gtk_grid_attach(GTK_GRID(dir_pack), blist,
					dir_columns[i], dir_rows[i], 1, 1);
		}


		frame = gtk_frame_new(_("Buttons:"));
		gtk_box_append(GTK_BOX(box2), frame);

		table = gtk_grid_new();
		gtk_widget_set_margin_start(table, 5);
		gtk_widget_set_margin_end(table, 5);
		gtk_widget_set_margin_top(table, 5);
		gtk_widget_set_margin_bottom(table, 5);
		gtk_grid_set_row_spacing(GTK_GRID(table), 5);
		gtk_grid_set_column_spacing(GTK_GRID(table), 5);
		gtk_grid_set_row_homogeneous(GTK_GRID(table), TRUE);
		gtk_grid_set_column_homogeneous(GTK_GRID(table), TRUE);
		gtk_frame_set_child(GTK_FRAME(frame), table);

		for (i = 0; i < joy_cfg.num_buttons; i++)
		{
			char *tmpstr = g_strdup_printf(_("Button %d:"), i + 1);
			label = gtk_label_new(tmpstr);
			g_free(tmpstr);
			gtk_label_set_xalign(GTK_LABEL(label), 1.0);
			gtk_grid_attach(GTK_GRID(table), label, 0, i, 1, 1);

			blist = joy_menus[8 + i];
			gtk_grid_attach(GTK_GRID(table), blist, 1, i, 1, 1);
		}


		box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
		gtk_box_set_homogeneous(GTK_BOX(box), TRUE);
		gtk_widget_set_halign(box, GTK_ALIGN_END);
		gtk_box_append(GTK_BOX(vbox), box);

		button = gtk_button_new_with_label(_("OK"));
		g_signal_connect(button, "clicked", G_CALLBACK(joyconf_ok_cb), NULL);
		gtk_box_append(GTK_BOX(box), button);
		gtk_window_set_default_widget(GTK_WINDOW(joyconf_mainwin), button);

		button = gtk_button_new_with_label(_("Cancel"));
		g_signal_connect(button, "clicked", G_CALLBACK(joyconf_cancel_cb), NULL);
		gtk_box_append(GTK_BOX(box), button);

		button = gtk_button_new_with_label(_("Apply"));
		g_signal_connect(button, "clicked", G_CALLBACK(joyconf_apply_cb), NULL);
		gtk_box_append(GTK_BOX(box), button);

		gtk_window_present(GTK_WINDOW(joyconf_mainwin));
	}
}
