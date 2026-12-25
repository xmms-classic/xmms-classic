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
#include <gtk/gtk.h>

#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_menu_tests.h"

gint cvr_menu_test_manage_calls;
gint cvr_menu_test_lyrics_calls;
gint cvr_menu_test_settings_calls;

/* cvr_manager.c, cvr_editor.c and cvr_dialogs.c are not linked into this
 * test binary; cvr_menu_model.c wires the menu actions to them, so provide
 * counting stand-ins. */
void cvr_manager_show(CvrState *st)
{
	(void) st;
	cvr_menu_test_manage_calls++;
}

void cvr_editor_show(CvrState *st)
{
	(void) st;
	cvr_menu_test_lyrics_calls++;
}

void cvr_dialogs_settings(CvrState *st)
{
	(void) st;
	cvr_menu_test_settings_calls++;
}

static void assert_item(GMenuModel *model, gint index, const gchar *label,
			const gchar *action)
{
	gchar *item_label = NULL;
	gchar *item_action = NULL;

	g_menu_model_get_item_attribute(model, index,
					G_MENU_ATTRIBUTE_LABEL, "s",
					&item_label);
	g_menu_model_get_item_attribute(model, index,
					G_MENU_ATTRIBUTE_ACTION, "s",
					&item_action);
	g_assert_cmpstr(item_label, ==, label);
	g_assert_cmpstr(item_action, ==, action);
	g_free(item_label);
	g_free(item_action);
}

static void test_items(void)
{
	CvrState *st = cvr_state_new();
	GMenu *menu = g_menu_new();
	GSimpleActionGroup *group = g_simple_action_group_new();
	guint n_sections;

	cvr_menu_build_model(menu, group, st);

	n_sections = g_menu_model_get_n_items(G_MENU_MODEL(menu));
	g_assert_cmpuint(n_sections, ==, 4);

	{
		GMenuModel *section;
		section = g_menu_model_get_item_link(G_MENU_MODEL(menu), 0,
						     G_MENU_LINK_SECTION);
		g_assert_nonnull(section);
		g_assert_cmpuint(g_menu_model_get_n_items(section), ==, 1);
		assert_item(section, 0, "Manage covers…", "menu.manage-covers");
		g_object_unref(section);
	}
	{
		GMenuModel *section;
		section = g_menu_model_get_item_link(G_MENU_MODEL(menu), 1,
						     G_MENU_LINK_SECTION);
		g_assert_nonnull(section);
		/* The lyrics section stays open for a future LRCLIB
		 * fetch entry, so it must have exactly one item now. */
		g_assert_cmpuint(g_menu_model_get_n_items(section), ==, 1);
		assert_item(section, 0, "Edit lyrics…", "menu.edit-lyrics");
		g_object_unref(section);
	}
	{
		GMenuModel *section;
		section = g_menu_model_get_item_link(G_MENU_MODEL(menu), 2,
						     G_MENU_LINK_SECTION);
		g_assert_nonnull(section);
		g_assert_cmpuint(g_menu_model_get_n_items(section), ==, 1);
		assert_item(section, 0, "Fullscreen", "menu.fullscreen");
		g_object_unref(section);
	}
	{
		GMenuModel *section;
		section = g_menu_model_get_item_link(G_MENU_MODEL(menu), 3,
						     G_MENU_LINK_SECTION);
		g_assert_nonnull(section);
		g_assert_cmpuint(g_menu_model_get_n_items(section), ==, 1);
		assert_item(section, 0, "Settings…", "menu.settings");
		g_object_unref(section);
	}

	g_object_unref(menu);
	g_object_unref(group);
	cvr_state_free(st);
}

static void test_fullscreen_checkmark(void)
{
	CvrState *st = cvr_state_new();
	GSimpleActionGroup *group;
	GSimpleAction *fullscreen;
	GVariant *state;

	st->cfg.fullscreen = TRUE;
	group = g_simple_action_group_new();
	cvr_menu_build_model(NULL, group, st);

	fullscreen = G_SIMPLE_ACTION(g_action_map_lookup_action(
		G_ACTION_MAP(group), "fullscreen"));
	g_assert_nonnull(fullscreen);
	state = g_action_get_state(G_ACTION(fullscreen));
	g_assert_true(g_variant_get_boolean(state));
	g_variant_unref(state);

	g_action_activate(G_ACTION(fullscreen), NULL);
	g_assert_false(st->cfg.fullscreen);
	state = g_action_get_state(G_ACTION(fullscreen));
	g_assert_false(g_variant_get_boolean(state));
	g_variant_unref(state);

	g_action_activate(G_ACTION(fullscreen), NULL);
	g_assert_true(st->cfg.fullscreen);

	g_object_unref(group);
	cvr_state_free(st);
}

static void test_action_wiring(void)
{
	CvrState *st = cvr_state_new();
	GSimpleActionGroup *group;
	GAction *action;

	cvr_menu_test_manage_calls = 0;
	cvr_menu_test_lyrics_calls = 0;
	cvr_menu_test_settings_calls = 0;

	group = g_simple_action_group_new();
	cvr_menu_build_model(NULL, group, st);

	action = g_action_map_lookup_action(G_ACTION_MAP(group),
					    "manage-covers");
	g_assert_nonnull(action);
	g_action_activate(action, NULL);
	g_assert_cmpint(cvr_menu_test_manage_calls, ==, 1);

	action = g_action_map_lookup_action(G_ACTION_MAP(group),
					    "edit-lyrics");
	g_assert_nonnull(action);
	g_action_activate(action, NULL);
	g_assert_cmpint(cvr_menu_test_lyrics_calls, ==, 1);

	action = g_action_map_lookup_action(G_ACTION_MAP(group), "settings");
	g_assert_nonnull(action);
	g_action_activate(action, NULL);
	g_assert_cmpint(cvr_menu_test_settings_calls, ==, 1);

	g_assert_null(g_action_map_lookup_action(G_ACTION_MAP(group),
						 "play-pause"));
	g_assert_null(g_action_map_lookup_action(G_ACTION_MAP(group),
						 "stop"));
	g_assert_null(g_action_map_lookup_action(G_ACTION_MAP(group),
						 "show-xmms"));
	g_assert_null(g_action_map_lookup_action(G_ACTION_MAP(group),
						 "hide"));

	g_object_unref(group);
	cvr_state_free(st);
}

void cvr_add_menu_tests(void)
{
	g_test_add_func("/coverviewerxp/menu/items", test_items);
	g_test_add_func("/coverviewerxp/menu/fullscreen-checkmark",
			test_fullscreen_checkmark);
	g_test_add_func("/coverviewerxp/menu/action-wiring", test_action_wiring);
}
