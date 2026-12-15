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

typedef struct
{
	GMenu *menu;
	GMenu *section;
} MainwinMenuLevel;

static GMenu *songname_menu;

GMenu *mainwin_songname_menu_model(void)
{
	return songname_menu;
}

static void mainwin_menu_append_entry(GMenu * menu,
				      const MainwinMenuEntry * entry)
{
	GMenuItem *item;
	gchar *action = g_strdup_printf("mw.%s", entry->id);

	item = g_menu_item_new(_(mainwin_menu_entry_label(entry)), action);
	g_free(action);
	if (entry->kind == MAINWIN_MENU_KIND_RADIO)
		g_menu_item_set_attribute_value(item, "target",
						g_variant_new_int32(entry->item));
	if (entry->accel)
		g_menu_item_set_attribute(item, "accel", "s", entry->accel);
	g_menu_append_item(menu, item);
	g_object_unref(item);
}

static void mainwin_menu_flush_section(MainwinMenuLevel * level)
{
	if (!level->section)
		return;
	if (g_menu_model_get_n_items(G_MENU_MODEL(level->section)) > 0)
		g_menu_append_section(level->menu, NULL,
				      G_MENU_MODEL(level->section));
	g_clear_object(&level->section);
}

static GMenu *mainwin_menu_open_submenu(GMenu * parent, const gchar * label)
{
	GMenu *submenu = g_menu_new();

	g_menu_append_submenu(parent, label, G_MENU_MODEL(submenu));
	return submenu;
}

void mainwin_build_menus(void)
{
	const MainwinMenuEntry *entries;
	GMenu *roots[MAINWIN_MENU_COUNT] = { NULL };
	MainwinMenuLevel stack[MAINWIN_MENU_MAX_DEPTH];
	GHashTable *actions;
	gsize count, i;
	guint depth = 0;

	mainwin_menu_set_action_group(g_simple_action_group_new());
	actions = g_hash_table_new(g_str_hash, g_str_equal);
	entries = mainwin_menu_table(&count);

	for (i = 0; i < count; i++)
	{
		const MainwinMenuEntry *entry = &entries[i];
		MainwinMenuLevel *level = depth ? &stack[depth - 1] : NULL;

		if (!level && entry->row != MAINWIN_MENU_ROW_ROOT)
			continue;

		switch (entry->row)
		{
		case MAINWIN_MENU_ROW_ROOT:
			g_return_if_fail(depth == 0);
			roots[entry->menu] = g_menu_new();
			stack[0].menu = roots[entry->menu];
			stack[0].section = NULL;
			depth = 1;
			break;
		case MAINWIN_MENU_ROW_SECTION:
			mainwin_menu_flush_section(level);
			level->section = g_menu_new();
			break;
		case MAINWIN_MENU_ROW_SUBMENU:
			g_return_if_fail(depth < MAINWIN_MENU_MAX_DEPTH);
			mainwin_menu_flush_section(level);
			stack[depth].menu =
				mainwin_menu_open_submenu(level->menu,
							  _(entry->label));
			stack[depth].section = NULL;
			depth++;
			break;
		case MAINWIN_MENU_ROW_SUBMENU_REF:
			mainwin_menu_flush_section(level);
			g_return_if_fail(roots[entry->submenu] != NULL);
			g_menu_append_submenu(level->menu, _(entry->label),
					      G_MENU_MODEL(roots[entry->submenu]));
			break;
		case MAINWIN_MENU_ROW_END:
			mainwin_menu_flush_section(level);
			if (depth > 1)
				g_clear_object(&level->menu);
			depth--;
			break;
		case MAINWIN_MENU_ROW_ITEM:
			if (!g_hash_table_contains(actions, entry->id))
			{
				mainwin_menu_register_item(entry);
				g_hash_table_add(actions, (gpointer) entry->id);
			}
			mainwin_menu_append_entry(
				level->section ? level->section : level->menu,
				entry);
			break;
		}
	}

	songname_menu = roots[MAINWIN_MENU_SONGNAME];
	mainwin_options_menu = roots[MAINWIN_MENU_OPTIONS];
	mainwin_vis_menu = roots[MAINWIN_MENU_VIS];
	mainwin_general_menu = roots[MAINWIN_MENU_GENERAL];
	util_menu_set_action_group("mw",
				   G_ACTION_GROUP(mainwin_menu_action_group()));
	g_hash_table_destroy(actions);
}
