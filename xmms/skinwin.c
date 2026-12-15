/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2001  Haavard Kvaalen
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
#include "libxmms/xmms_paths.h"

GtkWidget *skinwin, *skinwin_list, *skinwin_close;
GList *skinlist = NULL;

static gboolean skinwin_hide(GtkWidget * widget, gpointer data)
{
	gtk_widget_hide(skinwin);
	return TRUE;
}

void change_skin_event(GtkListBox * list, GtkListBoxRow * row, gpointer data)
{
	gint index;

	if (!row)
		return;
	index = gtk_list_box_row_get_index(row);
	if (index == 0)
		load_skin(NULL);
	else
		load_skin(((struct SkinNode *) g_list_nth(skinlist, index - 1)->data)->path);

}

static void enable_random_skin_event(GtkWidget * widget, gpointer data)
{
	cfg.random_skin_on_play = gtk_check_button_get_active(GTK_CHECK_BUTTON(widget));
}

void create_skin_window(void)
{
	GtkWidget *vbox, *hbox, *main_hbox, *separator, *scrolled_win, *checkbox;
	GtkWidget *header;

	skinwin = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(skinwin), _("Skin selector"));
	gtk_window_set_transient_for(GTK_WINDOW(skinwin), GTK_WINDOW(mainwin));
	widget_connect_close(skinwin, skinwin_hide, NULL);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(skinwin), vbox);

	header = gtk_label_new(_("Skins"));
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(vbox), header);
	skinwin_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(skinwin_list), GTK_SELECTION_SINGLE);
	g_signal_connect(skinwin_list, "row-selected",
			 G_CALLBACK(change_skin_event), NULL);
	scrolled_win = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_win), GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_win), skinwin_list);
	gtk_widget_set_margin_start(scrolled_win, 5);
	gtk_widget_set_margin_end(scrolled_win, 5);
	gtk_widget_set_margin_top(scrolled_win, 5);
	gtk_widget_set_margin_bottom(scrolled_win, 5);
	gtk_widget_set_size_request(scrolled_win, 250, 200);
	gtk_box_append(GTK_BOX(vbox), scrolled_win);
	gtk_widget_set_vexpand(scrolled_win, TRUE);

	separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(vbox), separator);

	main_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(vbox), main_hbox);

	checkbox = gtk_check_button_new_with_label(_("Select random skin on play"));
	gtk_box_append(GTK_BOX(main_hbox), checkbox);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(checkbox), cfg.random_skin_on_play);
	g_signal_connect(checkbox, "toggled", G_CALLBACK(enable_random_skin_event), NULL);

	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(hbox), TRUE);
	gtk_widget_set_halign(hbox, GTK_ALIGN_END);
	gtk_widget_set_hexpand(hbox, TRUE);
	gtk_box_append(GTK_BOX(main_hbox), hbox);
	skinwin_close = gtk_button_new_with_label(_("Close"));
	g_signal_connect_swapped(skinwin_close, "clicked",
				 G_CALLBACK(gtk_widget_hide), skinwin);
	gtk_box_append(GTK_BOX(hbox), skinwin_close);
	gtk_window_set_default_widget(GTK_WINDOW(skinwin), skinwin_close);
}

static void add_skin(gchar * skin)
{
	struct SkinNode *node = (struct SkinNode *) g_malloc(sizeof (struct SkinNode));
	gchar *tmp;

	node->path = skin;

	tmp = strrchr(skin, '/');
	if (!tmp)
		tmp = skin;
	node->name = (char *) g_malloc(strlen(tmp + 1) + 1);
	strcpy(node->name, tmp + 1);
	tmp = strrchr(node->name, '.');
	if (tmp)
	{
		if (!strcasecmp(tmp, ".zip"))
			*tmp = '\0';
		else if(!strcasecmp(tmp, ".wsz"))
			*tmp = '\0';
		else if (!strcasecmp(tmp, ".tgz"))
			*tmp = '\0';
		else if (!strcasecmp(tmp, ".gz"))
			*tmp = '\0';
		else if (!strcasecmp(tmp, ".bz2"))
			*tmp = '\0';
		else if (!strcasecmp(tmp, ".tar"))
			*tmp = '\0';
		tmp = strrchr(node->name, '.');
		if (tmp)
		{
			if (!strcasecmp(tmp, ".tar"))
				*tmp = '\0';
		}
	}
	skinlist = g_list_prepend(skinlist, node);
}

static void scan_skindir(char *path)
{
	DIR *dir;
	struct dirent *dirent;
	struct stat statbuf;
	char *file, *tmp;

	if ((dir = opendir(path)) != NULL)
	{
		while ((dirent = readdir(dir)) != NULL)
		{
			if (strcmp(dirent->d_name, ".") && strcmp(dirent->d_name, ".."))
			{
				file = g_strdup_printf("%s/%s", path, dirent->d_name);
				if (!stat(file, &statbuf))
				{
					if (S_ISDIR(statbuf.st_mode))
						add_skin(file);
					else if (S_ISREG(statbuf.st_mode))
					{
						tmp = strrchr(file, '.');
						if (tmp)
						{
							if (!strcasecmp(tmp, ".zip") ||
							    !strcasecmp(tmp, ".wsz") ||
							    !strcasecmp(tmp, ".tgz") ||
							    !strcasecmp(tmp, ".gz") ||
							    !strcasecmp(tmp, ".bz2"))
								add_skin(file);
							else
								g_free(file);
						}
						else
							g_free(file);
					}
					else
						g_free(file);
				}
				else
					g_free(file);
			}
		}
		closedir(dir);
	}
}

static gint skinlist_compare_func(gconstpointer a, gconstpointer b)
{
	return strcasecmp(((struct SkinNode *) a)->name, ((struct SkinNode *) b)->name);
}

static void skin_free_func(gpointer data, gpointer user_data)
{
	g_free(((struct SkinNode *) data)->name);
	g_free(((struct SkinNode *) data)->path);
	g_free(data);
}

static void skinwin_append_row(const gchar * name)
{
	GtkWidget *row = gtk_list_box_row_new();
	GtkWidget *label = gtk_label_new(name);

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
	gtk_list_box_append(GTK_LIST_BOX(skinwin_list), row);
}

void scan_skins(void)
{
	int i;
	GList *entry;
	char *none, *str, *skinsdir;
	gchar **list;

	none = _("(none)");
	if (skinlist)
	{
		g_list_foreach(skinlist, skin_free_func, NULL);
		g_list_free(skinlist);
	}
	skinlist = NULL;
	str = g_strconcat(g_get_home_dir(), "/.xmms/Skins", NULL);
	scan_skindir(str);
	g_free(str);
	str = g_strconcat(XMMS_DATA_DIR, "/Skins", NULL);
	scan_skindir(str);
	g_free(str);
	skinlist = g_list_sort(skinlist, skinlist_compare_func);
	skinsdir = getenv("SKINSDIR");
	if (skinsdir)
	{
		list = g_strsplit(skinsdir, ":", 0);
		i = 0;
		while (list[i])
			scan_skindir(list[i++]);
	}

	for (;;)
	{
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(
			GTK_LIST_BOX(skinwin_list), 0);

		if (!row)
			break;
		gtk_list_box_remove(GTK_LIST_BOX(skinwin_list), GTK_WIDGET(row));
	}
	skinwin_append_row(none);
	if (!skin->path)
		gtk_list_box_select_row(GTK_LIST_BOX(skinwin_list),
					gtk_list_box_get_row_at_index(GTK_LIST_BOX(skinwin_list), 0));

	for (i = 0; i < g_list_length(skinlist); i++)
	{
		entry = g_list_nth(skinlist, i);
		skinwin_append_row(((struct SkinNode *) entry->data)->name);
		if (skin->path)
			if (!strcmp(((struct SkinNode *) entry->data)->path, skin->path))
				gtk_list_box_select_row(GTK_LIST_BOX(skinwin_list),
							gtk_list_box_get_row_at_index(GTK_LIST_BOX(skinwin_list), i + 1));
	}
}

void show_skin_window(void)
{
	scan_skins();
	gtk_window_present(GTK_WINDOW(skinwin));
	gtk_widget_grab_focus(skinwin_list);
}
