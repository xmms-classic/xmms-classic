/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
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
#include "playlistwin_internal.h"

GSimpleActionGroup *playlistwin_menu_actions;
GMenu *playlistwin_sort_menu, *playlistwin_sub_menu;
GMenu *playlistwin_popup_menu;

void playlistwin_sort_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
		case PLAYLISTWIN_SORT_BYTITLE:
			playlist_sort_by_title();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_BYFILENAME:
			playlist_sort_by_filename();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_BYPATH:
			playlist_sort_by_path();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_BYDATE:
			playlist_sort_by_date();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_BYTITLE:
			playlist_sort_selected_by_title();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_BYFILENAME:
			playlist_sort_selected_by_filename();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_BYPATH:
			playlist_sort_selected_by_path();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_BYDATE:
			playlist_sort_selected_by_date();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_REVERSE:
			playlist_reverse();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_RANDOMIZE:
			playlist_random();
			playlistwin_update_list();
			break;
		case PLAYLISTWIN_SORT_SEL_RANDOMIZE:
			playlist_randomize_selected();
			playlistwin_update_list();
			break;
	}
}

void playlistwin_sub_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
		case PLAYLISTWIN_REMOVE_DEAD_FILES:
			playlist_remove_dead_files();
			break;
		case PLAYLISTWIN_PHYSICALLY_DELETE:
			playlistwin_physically_delete();
			break;
	}
}

static void playlistwin_sort_action(GSimpleAction * action,
				    GVariant * parameter, gpointer data)
{
	playlistwin_sort_menu_callback(NULL, GPOINTER_TO_INT(data), NULL);
}

static void playlistwin_sub_action(GSimpleAction * action,
				   GVariant * parameter, gpointer data)
{
	playlistwin_sub_menu_callback(NULL, GPOINTER_TO_INT(data), NULL);
}

static void playlistwin_popup_action(GSimpleAction * action,
				     GVariant * parameter, gpointer data)
{
	playlistwin_popup_menu_callback(NULL, GPOINTER_TO_INT(data), NULL);
}

static void playlistwin_add_action(const gchar * name, gint value,
				   GCallback activate)
{
	GSimpleAction *action = g_simple_action_new(name, NULL);

	g_signal_connect(action, "activate", activate, GINT_TO_POINTER(value));
	g_action_map_add_action(G_ACTION_MAP(playlistwin_menu_actions),
				G_ACTION(action));
	g_object_unref(action);
}

void playlistwin_build_menus(void)
{
	GMenu *menu, *section, *branch;

	playlistwin_menu_actions = g_simple_action_group_new();

	menu = g_menu_new();
	branch = g_menu_new();
	g_menu_append(branch, _("By Title"), "pl.sort-by-title");
	g_menu_append(branch, _("By Filename"), "pl.sort-by-filename");
	g_menu_append(branch, _("By Path + Filename"), "pl.sort-by-path");
	g_menu_append(branch, _("By Date"), "pl.sort-by-date");
	g_menu_append_submenu(menu, _("Sort List"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	g_menu_append(branch, _("Sort By Title"), "pl.sort-sel-by-title");
	g_menu_append(branch, _("Sort By Filename"), "pl.sort-sel-by-filename");
	g_menu_append(branch, _("Sort By Path + Filename"), "pl.sort-sel-by-path");
	g_menu_append(branch, _("Sort By Date"), "pl.sort-sel-by-date");
	g_menu_append(branch, _("Randomize"), "pl.sort-sel-randomize");
	g_menu_append_submenu(menu, _("Selection"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	g_menu_append(branch, _("Randomize List"), "pl.sort-randomize");
	g_menu_append(branch, _("Reverse List"), "pl.sort-reverse");
	g_menu_append_section(menu, NULL, G_MENU_MODEL(branch));
	playlistwin_sort_menu = menu;

	playlistwin_add_action("sort-by-title", PLAYLISTWIN_SORT_BYTITLE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-by-filename", PLAYLISTWIN_SORT_BYFILENAME,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-by-path", PLAYLISTWIN_SORT_BYPATH,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-by-date", PLAYLISTWIN_SORT_BYDATE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-by-title",
			       PLAYLISTWIN_SORT_SEL_BYTITLE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-by-filename",
			       PLAYLISTWIN_SORT_SEL_BYFILENAME,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-by-path", PLAYLISTWIN_SORT_SEL_BYPATH,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-by-date",
			       PLAYLISTWIN_SORT_SEL_BYDATE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-sel-randomize",
			       PLAYLISTWIN_SORT_SEL_RANDOMIZE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-randomize", PLAYLISTWIN_SORT_RANDOMIZE,
			       (GCallback) playlistwin_sort_action);
	playlistwin_add_action("sort-reverse", PLAYLISTWIN_SORT_REVERSE,
			       (GCallback) playlistwin_sort_action);

	menu = g_menu_new();
	g_menu_append(menu, _("Remove Dead Files"), "pl.remove-dead-files");
	g_menu_append(menu, _("Physically Delete Files"),
		      "pl.physically-delete");
	playlistwin_sub_menu = menu;
	playlistwin_add_action("remove-dead-files",
			       PLAYLISTWIN_REMOVE_DEAD_FILES,
			       (GCallback) playlistwin_sub_action);
	playlistwin_add_action("physically-delete",
			       PLAYLISTWIN_PHYSICALLY_DELETE,
			       (GCallback) playlistwin_sub_action);

	menu = g_menu_new();
	g_menu_append(menu, _("View File Info"), "pl.view-file-info");
	g_menu_append(menu, _("Queue - Unqueue"), "pl.queue");
	g_menu_append(menu, _("Queue manager"), "pl.queue-manager");

	section = g_menu_new();

	branch = g_menu_new();
	g_menu_append(branch, _("File"), "pl.add-file");
	g_menu_append(branch, _("Directory"), "pl.add-directory");
	g_menu_append(branch, _("Url"), "pl.add-url");
	g_menu_append_submenu(section, _("Add"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	g_menu_append(branch, _("Selected"), "pl.remove-selected");
	g_menu_append(branch, _("Crop"), "pl.remove-crop");
	g_menu_append(branch, _("All"), "pl.remove-all");
	g_menu_append_submenu(branch, _("Misc"),
			      G_MENU_MODEL(playlistwin_sub_menu));
	g_menu_append_submenu(section, _("Remove"), G_MENU_MODEL(branch));

	branch = g_menu_new();
	g_menu_append(branch, _("Select All"), "pl.select-all");
	g_menu_append(branch, _("Select None"), "pl.select-none");
	g_menu_append(branch, _("Invert Selection"), "pl.invert-selection");
	{
		GMenu *tail = g_menu_new();

		g_menu_append(tail, _("Read Extended Info"),
			      "pl.read-extended-info");
		g_menu_append_section(branch, NULL, G_MENU_MODEL(tail));
	}
	g_menu_append_submenu(section, _("Selection"), G_MENU_MODEL(branch));

	g_menu_append_submenu(section, _("Sort"),
			      G_MENU_MODEL(playlistwin_sort_menu));

	branch = g_menu_new();
	g_menu_append(branch, _("Load List"), "pl.plist-load");
	g_menu_append(branch, _("Save List"), "pl.plist-save");
	g_menu_append(branch, _("New List"), "pl.plist-new");
	g_menu_append_submenu(section, _("Playlist"), G_MENU_MODEL(branch));

	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
	playlistwin_popup_menu = menu;

	playlistwin_add_action("view-file-info", MISC_FILEINFO,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("queue", MISC_QUEUE,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("queue-manager", MISC_QUEUE_MANAGER,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("add-file", ADD_FILE,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("add-directory", ADD_DIR,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("add-url", ADD_URL,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("remove-selected", SUB_SELECTED,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("remove-crop", SUB_CROP,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("remove-all", SUB_ALL,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("select-all", SEL_ALL,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("select-none", SEL_ZERO,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("invert-selection", SEL_INV,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("read-extended-info", SEL_LOOKUP,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("plist-load", PLIST_LOAD,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("plist-save", PLIST_SAVE,
			       (GCallback) playlistwin_popup_action);
	playlistwin_add_action("plist-new", PLIST_NEW,
			       (GCallback) playlistwin_popup_action);
}

void playlistwin_pop_menu(GtkWidget ** slot, GMenu * model,
				 gint x_root, gint y_root)
{
	util_menu_popup_flyout(slot, G_MENU_MODEL(model), playlistwin_area,
			       G_ACTION_GROUP(playlistwin_menu_actions),
			       x_root, y_root);
}

void playlistwin_menu_set_sensitive(const gchar *name,
					   gboolean sensitive)
{
	GAction *action;

	action = g_action_map_lookup_action(G_ACTION_MAP(playlistwin_menu_actions),
					    name);
	if (action)
		g_simple_action_set_enabled(G_SIMPLE_ACTION(action), sensitive);
}

void playlistwin_set_sensitive_popupmenu(void)
{
	gboolean set;

	set = playlist_get_num_selected() > 0;

	playlistwin_menu_set_sensitive("remove-selected", set);
	playlistwin_menu_set_sensitive("read-extended-info", set);
	playlistwin_menu_set_sensitive("physically-delete", set);
}

void playlistwin_set_sensitive_sortmenu(void)
{
	gboolean set;

	set = playlist_get_num_selected() > 1;

	playlistwin_menu_set_sensitive("sort-sel-by-title", set);
	playlistwin_menu_set_sensitive("sort-sel-by-filename", set);
	playlistwin_menu_set_sensitive("sort-sel-by-path", set);
	playlistwin_menu_set_sensitive("sort-sel-by-date", set);
	playlistwin_menu_set_sensitive("sort-sel-randomize", set);
}

void playlistwin_show_sub_misc_menu(void)
{
	WidgetEvent event;

	playlistwin_menu_set_sensitive("physically-delete",
				       playlist_get_num_selected() > 0);
	memset(&event, 0, sizeof(event));
	widget_event_update_pointer(playlistwin, &event);
	playlistwin_popup_pos = 0;
	playlistwin_pop_menu(&playlistwin_sub_popover, playlistwin_sub_menu,
			     event.x_root, event.y_root);
}

void playlistwin_popup_handler(int item)
{
	switch (item)
	{
		case ADD_URL:
			playlistwin_show_add_url_window();
			break;
		case ADD_DIR:
			playlistwin_show_dirbrowser();
			break;
		case ADD_FILE:
			playlistwin_show_filebrowser();
			break;

		case SUB_MISC:
			playlistwin_show_sub_misc_menu();
			break;
		case SUB_ALL:
			playlist_clear();
			mainwin_clear_song_info();
			mainwin_set_info_text();
			break;
		case SUB_CROP:
			playlist_delete(TRUE);
			break;
		case SUB_SELECTED:
			playlist_delete(FALSE);
			break;

		case SEL_INV:
			playlistwin_inverse_selection();
			break;
		case SEL_ZERO:
			playlistwin_select_none();
			break;
		case SEL_ALL:
			playlistwin_select_all();
			break;

		case MISC_SORT: {
			WidgetEvent event;

			playlistwin_set_sensitive_sortmenu();
			memset(&event, 0, sizeof(event));
			widget_event_update_pointer(playlistwin, &event);
			playlistwin_popup_pos = 0;
			playlistwin_pop_menu(&playlistwin_sort_popover,
					     playlistwin_sort_menu,
					     event.x_root, event.y_root);
			break;
		}
		case MISC_FILEINFO:
			playlistwin_fileinfo();
			break;
		case MISC_MISCOPTS:
			break;

		case PLIST_NEW:
			playlist_clear();
			mainwin_clear_song_info();
			mainwin_set_info_text();
			break;
		case PLIST_SAVE:
			playlistwin_show_save_filesel();
			break;
		case PLIST_LOAD:
			playlistwin_show_load_filesel();
			break;
	}
}

void playlistwin_popup_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	int pos = playlistwin_popup_pos;
	switch (action)
	{
		case MISC_FILEINFO:
			if (pos == 0)
				playlistwin_fileinfo();
			else if (pos != -1)
				playlist_fileinfo(pos - 1);
			break;
		case MISC_QUEUE:
			if (pos == 0 || (pos != -1 && playlist_is_position_selected(pos - 1)))
				playlist_queue_selected();
			else if (pos != -1)
				playlist_queue_position(pos - 1);
			break;
		case MISC_QUEUE_MANAGER:
			mainwin_queue_manager();
			break;
		case SEL_LOOKUP:
			playlist_read_info_selection();
			break;
		default:
			playlistwin_popup_handler(action);
	}
}
