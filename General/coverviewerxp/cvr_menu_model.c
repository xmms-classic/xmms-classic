/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "cvr_ui.h"

static void manage_activated(GSimpleAction *action, GVariant *parameter,
			     gpointer data)
{
	CvrState *st = data;

	(void) action;
	(void) parameter;
	cvr_manager_show(st);
}

static void edit_lyrics_activated(GSimpleAction *action, GVariant *parameter,
				  gpointer data)
{
	CvrState *st = data;

	(void) action;
	(void) parameter;
	cvr_editor_show(st);
}

static void settings_activated(GSimpleAction *action, GVariant *parameter,
			       gpointer data)
{
	CvrState *st = data;

	(void) action;
	(void) parameter;
	cvr_dialogs_settings(st);
}

static void fullscreen_activated(GSimpleAction *action, GVariant *parameter,
				 gpointer data)
{
	CvrState *st = data;

	(void) parameter;
	cvr_window_toggle_fullscreen(st);
	g_simple_action_set_state(action,
				  g_variant_new_boolean(st->cfg.fullscreen));
}

static void add_action(GSimpleActionGroup *group, const gchar *name,
		       GCallback activate, CvrState *st)
{
	GSimpleAction *action = g_simple_action_new(name, NULL);

	g_signal_connect(action, "activate", activate, st);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);
}

static void add_section(GMenu *menu, const gchar *label, const gchar *action)
{
	GMenuItem *item = g_menu_item_new(label, action);
	GMenu *section = g_menu_new();

	g_menu_append_item(section, item);
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
	g_object_unref(section);
	g_object_unref(item);
}

void cvr_menu_build_model(GMenu *menu, GSimpleActionGroup *group, CvrState *st)
{
	GSimpleAction *fullscreen;

	g_return_if_fail(group != NULL);
	g_return_if_fail(st != NULL);

	add_action(group, "manage-covers", G_CALLBACK(manage_activated), st);
	add_action(group, "edit-lyrics", G_CALLBACK(edit_lyrics_activated), st);
	fullscreen = g_simple_action_new_stateful(
		"fullscreen", NULL, g_variant_new_boolean(st->cfg.fullscreen));
	g_signal_connect(fullscreen, "activate",
			 G_CALLBACK(fullscreen_activated), st);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(fullscreen));
	g_object_unref(fullscreen);
	add_action(group, "settings", G_CALLBACK(settings_activated), st);

	if (!menu)
		return;

	/* Sections render as separator-separated groups in the popover
	 * menu; the lyrics section reserves room for a future LRCLIB
	 * fetch entry. */
	add_section(menu, "Manage covers…", "menu.manage-covers");
	add_section(menu, "Edit lyrics…", "menu.edit-lyrics");
	add_section(menu, "Fullscreen", "menu.fullscreen");
	add_section(menu, "Settings…", "menu.settings");
}
