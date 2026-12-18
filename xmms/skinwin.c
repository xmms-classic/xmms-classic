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
static GtkWidget *skinwin_hint;
static GtkWidget *skinwin_dir_link;

static gboolean skinwin_hide(GtkWidget * widget, gpointer data)
{
	gtk_widget_set_visible(skinwin, FALSE);
	return TRUE;
}

static void skinwin_close_clicked(GtkButton * button, gpointer data)
{
	(void) button;
	(void) data;
	gtk_widget_set_visible(skinwin, FALSE);
}

static gboolean skinwin_keypress_cb(GtkWidget * widget, WidgetEvent * event,
				    gpointer data)
{
	if (event && event->keyval == GDK_KEY_Escape)
	{
		gtk_widget_set_visible(skinwin, FALSE);
		return TRUE;
	}
	return FALSE;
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
	GtkWidget *vbox, *header_box, *main_hbox, *separator, *scrolled_win, *checkbox;
	GtkWidget *header, *link_label;

	skinwin = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(skinwin), _("Skin selector"));
	gtk_window_set_transient_for(GTK_WINDOW(skinwin), GTK_WINDOW(mainwin));
	gtk_window_set_default_size(GTK_WINDOW(skinwin), 420, 480);
	gtk_widget_set_size_request(skinwin, 360, 380);
	widget_connect_close(skinwin, skinwin_hide, NULL);
	widget_connect_key(skinwin, skinwin_keypress_cb, NULL);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_start(vbox, 18);
	gtk_widget_set_margin_end(vbox, 18);
	gtk_widget_set_margin_top(vbox, 18);
	gtk_widget_set_margin_bottom(vbox, 18);
	gtk_window_set_child(GTK_WINDOW(skinwin), vbox);

	header_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	header = gtk_label_new(_("Skins"));
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_widget_add_css_class(header, "title-2");
	gtk_box_append(GTK_BOX(header_box), header);
	skinwin_hint = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(skinwin_hint), 0.0);
	gtk_label_set_wrap(GTK_LABEL(skinwin_hint), TRUE);
	gtk_label_set_wrap_mode(GTK_LABEL(skinwin_hint), PANGO_WRAP_WORD_CHAR);
	gtk_widget_set_hexpand(skinwin_hint, TRUE);
	gtk_widget_add_css_class(skinwin_hint, "dim-label");
	gtk_box_append(GTK_BOX(header_box), skinwin_hint);

	skinwin_dir_link = gtk_link_button_new("");
	gtk_widget_set_halign(skinwin_dir_link, GTK_ALIGN_START);
	gtk_widget_set_margin_top(skinwin_dir_link, 4);
	link_label = gtk_button_get_child(GTK_BUTTON(skinwin_dir_link));
	if (GTK_IS_LABEL(link_label))
	{
		gtk_label_set_ellipsize(GTK_LABEL(link_label),
					PANGO_ELLIPSIZE_END);
		gtk_label_set_max_width_chars(GTK_LABEL(link_label), 42);
	}
	gtk_box_append(GTK_BOX(header_box), skinwin_dir_link);
	gtk_box_append(GTK_BOX(vbox), header_box);

	skinwin_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(skinwin_list), GTK_SELECTION_SINGLE);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(skinwin_list), TRUE);
	g_signal_connect(skinwin_list, "row-activated",
			 G_CALLBACK(change_skin_event), NULL);
	scrolled_win = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_win), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_win), skinwin_list);
	gtk_widget_add_css_class(scrolled_win, "frame");
	gtk_widget_set_hexpand(scrolled_win, TRUE);
	gtk_widget_set_vexpand(scrolled_win, TRUE);
	gtk_box_append(GTK_BOX(vbox), scrolled_win);

	separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(vbox), separator);

	main_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_box_append(GTK_BOX(vbox), main_hbox);

	checkbox = gtk_check_button_new_with_label(_("Select random skin on play"));
	gtk_widget_set_hexpand(checkbox, TRUE);
	gtk_widget_set_halign(checkbox, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(main_hbox), checkbox);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(checkbox), cfg.random_skin_on_play);
	g_signal_connect(checkbox, "toggled", G_CALLBACK(enable_random_skin_event), NULL);

	skinwin_close = gtk_button_new_with_label(_("Close"));
	g_signal_connect(skinwin_close, "clicked",
			 G_CALLBACK(skinwin_close_clicked), NULL);
	gtk_box_append(GTK_BOX(main_hbox), skinwin_close);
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
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_widget_set_hexpand(label, TRUE);
	gtk_widget_set_margin_start(label, 4);
	gtk_widget_set_margin_end(label, 4);
	gtk_widget_set_margin_top(label, 4);
	gtk_widget_set_margin_bottom(label, 4);
	gtk_widget_set_tooltip_text(label, name);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
	gtk_list_box_append(GTK_LIST_BOX(skinwin_list), row);
}

void scan_skins(void)
{
	int i;
	GList *entry;
	char *none, *str, *skinsdir;
	gchar **list;
	gchar *hint;
	guint count;

	none = _("(none)");
	if (skinlist)
	{
		g_list_foreach(skinlist, skin_free_func, NULL);
		g_list_free(skinlist);
	}
	skinlist = NULL;
	str = xmms_user_path("Skins");
	scan_skindir(str);
	g_free(str);
	str = g_strconcat(XMMS_DATA_DIR, "/Skins", NULL);
	scan_skindir(str);
	g_free(str);
	skinsdir = getenv("SKINSDIR");
	if (skinsdir)
	{
		list = g_strsplit(skinsdir, ":", 0);
		i = 0;
		while (list[i])
			scan_skindir(list[i++]);
		g_strfreev(list);
	}
	skinlist = g_list_sort(skinlist, skinlist_compare_func);

	count = g_list_length(skinlist);
	if (count == 0)
		hint = g_strdup(_("No skins found. Add skin folders or archives to the folder below."));
	else
		hint = g_strdup_printf(ngettext("%u skin found. Select one to apply it.",
					       "%u skins found. Select one to apply it.",
					       count), count);
	if (skinwin_hint)
		gtk_label_set_text(GTK_LABEL(skinwin_hint), hint);
	g_free(hint);

	str = xmms_user_path("Skins");
	if (skinwin_dir_link)
	{
		char *uri = g_filename_to_uri(str, NULL, NULL);
		GtkWidget *link_label =
			gtk_button_get_child(GTK_BUTTON(skinwin_dir_link));

		if (uri)
			gtk_link_button_set_uri(GTK_LINK_BUTTON(skinwin_dir_link),
						uri);
		if (GTK_IS_LABEL(link_label))
			gtk_label_set_text(GTK_LABEL(link_label), str);
		gtk_widget_set_tooltip_text(skinwin_dir_link, str);
		g_free(uri);
	}
	g_free(str);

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
