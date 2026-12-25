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

static GSimpleActionGroup *menu_actions = NULL;
MenuRow *mainwin_menurow;

void mainwin_menu_create_row(void)
{
	mainwin_menurow = create_menurow(&mainwin_wlist, mainwin_bg, 10, 22, 304, 0, 304, 44, mainwin_mr_change, mainwin_mr_release, SKIN_TITLEBAR);
	mainwin_menurow->mr_doublesize_selected = cfg.skin_enlarge;
	mainwin_menurow->mr_always_selected = cfg.always_on_top;
}

GSimpleActionGroup *mainwin_menu_action_group(void)
{
	return menu_actions;
}

void mainwin_menu_set_action_group(GSimpleActionGroup *group)
{
	menu_actions = group;
}

static void mainwin_menu_dispatch(guint menu, guint item)
{
	XMMS_TRACE_CALLBACK("shortcut");
	switch (menu)
	{
		case MAINWIN_MENU_OPTIONS:
			mainwin_options_menu_callback(NULL, item, NULL);
			break;
		case MAINWIN_MENU_SONGNAME:
			mainwin_songname_menu_callback(NULL, item, NULL);
			break;
		case MAINWIN_MENU_VIS:
			mainwin_vis_menu_callback(NULL, item, NULL);
			break;
		case MAINWIN_MENU_GENERAL:
			mainwin_general_menu_callback(NULL, item, NULL);
			break;
	}
}

static void mainwin_menu_plain_cb(GSimpleAction * action, GVariant * parameter,
				  gpointer data)
{
	const MainwinMenuEntry *entry = data;

	(void) action;
	(void) parameter;
	mainwin_menu_dispatch(entry->menu, entry->item);
}

static void mainwin_menu_toggle_cb(GSimpleAction * action, GVariant * parameter,
				   gpointer data)
{
	const MainwinMenuEntry *entry = data;
	GVariant *state;
	gboolean on = TRUE;

	(void) parameter;
	state = g_action_get_state(G_ACTION(action));
	if (state)
	{
		on = !g_variant_get_boolean(state);
		g_variant_unref(state);
	}
	g_simple_action_set_state(action, g_variant_new_boolean(on));
	mainwin_menu_dispatch(entry->menu, entry->item);
}

static void mainwin_menu_radio_cb(GSimpleAction * action, GVariant * parameter,
				  gpointer data)
{
	const MainwinMenuEntry *entry = data;
	gint item_value;

	if (!parameter)
		return;
	item_value = g_variant_get_int32(parameter);
	g_simple_action_set_state(action, g_variant_new_int32(item_value));
	mainwin_menu_dispatch(entry->menu, (guint) item_value);
}

static GAction *mainwin_menu_action(const gchar * name)
{
	GAction *action;

	if (!menu_actions)
		return NULL;
	action = g_action_map_lookup_action(G_ACTION_MAP(menu_actions),
					    name);
	return action;
}

void mainwin_menu_register_item(const MainwinMenuEntry * entry)
{
	GSimpleAction *action;
	GCallback activate = G_CALLBACK(mainwin_menu_plain_cb);

	if (entry->kind == MAINWIN_MENU_KIND_TOGGLE)
	{
		action = g_simple_action_new_stateful(entry->id, NULL,
				g_variant_new_boolean(
					mainwin_menu_entry_state(entry)));
		activate = G_CALLBACK(mainwin_menu_toggle_cb);
	}
	else if (entry->kind == MAINWIN_MENU_KIND_RADIO)
	{
		action = g_simple_action_new_stateful(entry->id,
				G_VARIANT_TYPE_INT32,
				g_variant_new_int32(
					mainwin_menu_entry_state(entry)));
		activate = G_CALLBACK(mainwin_menu_radio_cb);
	}
	else
		action = g_simple_action_new(entry->id, NULL);

	if (!mainwin_menu_entry_enabled(entry))
		g_simple_action_set_enabled(action, FALSE);
	g_signal_connect(action, "activate", activate, (gpointer) entry);
	g_action_map_add_action(G_ACTION_MAP(menu_actions), G_ACTION(action));
	g_object_unref(action);
}

gboolean mainwin_menu_get_checked(const gchar * name)
{
	GAction *action = mainwin_menu_action(name);
	GVariant *state;
	gboolean on = FALSE;

	if (!action || !G_IS_SIMPLE_ACTION(action))
		return FALSE;
	state = g_action_get_state(action);
	if (state && g_variant_is_of_type(state, G_VARIANT_TYPE_BOOLEAN))
		on = g_variant_get_boolean(state);
	g_clear_pointer(&state, g_variant_unref);
	return on;
}

void mainwin_menu_set_checked(const gchar * name, gboolean checked)
{
	GAction *action = mainwin_menu_action(name);

	if (action && G_IS_SIMPLE_ACTION(action))
		g_simple_action_set_state(G_SIMPLE_ACTION(action),
					  g_variant_new_boolean(checked));
}

static void mainwin_menu_set_radio(const gchar * name, gint item_value)
{
	GAction *action = mainwin_menu_action(name);

	if (action && G_IS_SIMPLE_ACTION(action))
		g_simple_action_set_state(G_SIMPLE_ACTION(action),
					  g_variant_new_int32(item_value));
}

static gint mainwin_menu_get_radio(const gchar * name)
{
	GAction *action = mainwin_menu_action(name);
	GVariant *state;
	gint value = -1;

	if (!action || !G_IS_SIMPLE_ACTION(action))
		return -1;
	state = g_action_get_state(action);
	if (state && g_variant_is_of_type(state, G_VARIANT_TYPE_INT32))
		value = g_variant_get_int32(state);
	g_clear_pointer(&state, g_variant_unref);
	return value;
}

void mainwin_menu_sync_checked(const gchar * name, gboolean checked)
{
	const MainwinMenuEntry *entry = mainwin_menu_find(name);
	gboolean was = mainwin_menu_get_checked(name);

	mainwin_menu_set_checked(name, checked);
	if (entry && was != checked)
		mainwin_menu_dispatch(entry->menu, entry->item);
}

void mainwin_menu_sync_radio(const gchar * name, gint item_value)
{
	const MainwinMenuEntry *entry = mainwin_menu_find(name);
	gint was = mainwin_menu_get_radio(name);

	mainwin_menu_set_radio(name, item_value);
	if (entry && was != item_value)
		mainwin_menu_dispatch(entry->menu, (guint) item_value);
}

void mainwin_widget_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static gboolean mainwin_accelerator_cb(GtkWidget * widget, GVariant * args,
				       gpointer data)
{
	const MainwinMenuEntry *entry = data;

	(void) widget;
	(void) args;
	if (!menu_actions)
		return TRUE;
	if (!mainwin_menu_entry_enabled(entry))
		return TRUE;
	g_action_group_activate_action(G_ACTION_GROUP(menu_actions), entry->id,
				       entry->kind == MAINWIN_MENU_KIND_RADIO ?
				       g_variant_new_int32(entry->item) : NULL);
	return TRUE;
}

void mainwin_install_accelerators(GtkWidget * window)
{
	GtkEventController *controller;
	GtkShortcutController *shortcuts;
	const MainwinMenuEntry *entries;
	gsize count, i;

	controller = gtk_shortcut_controller_new();
	shortcuts = GTK_SHORTCUT_CONTROLLER(controller);
	gtk_shortcut_controller_set_scope(shortcuts, GTK_SHORTCUT_SCOPE_MANAGED);
	entries = mainwin_menu_table(&count);
	for (i = 0; i < count; i++)
	{
		const MainwinMenuEntry *entry = &entries[i];
		guint key;
		GdkModifierType mods;

		if (entry->row != MAINWIN_MENU_ROW_ITEM || !entry->accel)
			continue;
		if (!gtk_accelerator_parse(entry->accel, &key, &mods))
			continue;
		gtk_shortcut_controller_add_shortcut(shortcuts,
				gtk_shortcut_new(gtk_keyval_trigger_new(key, mods),
				gtk_callback_action_new(mainwin_accelerator_cb,
							(gpointer) entry,
							NULL)));
	}
	gtk_widget_add_controller(window, GTK_EVENT_CONTROLLER(controller));
}

gboolean mainwin_menu_inside(gint x, gint y)
{
	return inside_widget(x, y, mainwin_menubtn) ||
		inside_widget(x, y, mainwin_minimize) ||
		inside_widget(x, y, mainwin_shade) ||
		inside_widget(x, y, mainwin_close) ||
		inside_widget(x, y, mainwin_menurow);
}
