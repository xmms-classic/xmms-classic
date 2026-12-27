/*  XMMS - Cross-platform multimedia player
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

#include "../xmms/main_internal.h"

Config cfg;

static void test_rows_are_well_formed(void)
{
	const MainwinMenuEntry *entries;
	GHashTable *items;
	gboolean seen_root[MAINWIN_MENU_COUNT] = { FALSE };
	gint depth = 0;
	gint max_depth = 0;
	gsize count, i;

	entries = mainwin_menu_table(&count);
	items = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	g_assert_cmpuint(count, >, 0);

	for (i = 0; i < count; i++)
	{
		const MainwinMenuEntry *entry = &entries[i];

		switch (entry->row)
		{
		case MAINWIN_MENU_ROW_ROOT:
			g_assert_cmpint(depth, ==, 0);
			g_assert_cmpint(entry->menu, >=, 0);
			g_assert_cmpint(entry->menu, <, MAINWIN_MENU_COUNT);
			g_assert_false(seen_root[entry->menu]);
			seen_root[entry->menu] = TRUE;
			depth = 1;
			break;
		case MAINWIN_MENU_ROW_SECTION:
			g_assert_cmpint(depth, >, 0);
			break;
		case MAINWIN_MENU_ROW_SUBMENU:
			g_assert_cmpint(depth, >, 0);
			g_assert_nonnull(entry->label);
			depth++;
			max_depth = MAX(max_depth, depth);
			break;
		case MAINWIN_MENU_ROW_SUBMENU_REF:
			g_assert_cmpint(depth, >, 0);
			g_assert_nonnull(entry->label);
			g_assert_cmpint(entry->submenu, >=, 0);
			g_assert_cmpint(entry->submenu, <, MAINWIN_MENU_COUNT);
			g_assert_true(seen_root[entry->submenu]);
			break;
		case MAINWIN_MENU_ROW_END:
			g_assert_cmpint(depth, >, 0);
			depth--;
			break;
		case MAINWIN_MENU_ROW_ITEM:
		{
			gchar *key;
			gboolean duplicate;

			g_assert_cmpint(depth, >, 0);
			g_assert_nonnull(entry->id);
			g_assert_nonnull(entry->label);
			g_assert_cmpint(entry->menu, >=, 0);
			g_assert_cmpint(entry->menu, <, MAINWIN_MENU_COUNT);
			if (entry->kind == MAINWIN_MENU_KIND_PLAIN)
				g_assert_null(entry->value);
			else
				g_assert_nonnull(entry->value);
			key = g_strdup_printf("%s:%d", entry->id,
					      entry->item);
			duplicate = g_hash_table_contains(items, key);
			g_assert_false(duplicate);
			g_hash_table_add(items, key);
			break;
		}
		}
	}

	g_hash_table_destroy(items);
	g_assert_cmpint(depth, ==, 0);
	g_assert_cmpint(max_depth, <=, MAINWIN_MENU_MAX_DEPTH);
	for (i = 0; i < MAINWIN_MENU_COUNT; i++)
		g_assert_true(seen_root[i]);
}

static void test_accelerators_are_unique(void)
{
	const MainwinMenuEntry *entries;
	GHashTable *seen;
	gsize count, i;

	seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	entries = mainwin_menu_table(&count);
	for (i = 0; i < count; i++)
	{
		const MainwinMenuEntry *entry = &entries[i];
		guint key;
		GdkModifierType mods;
		gchar *binding;
		gboolean parsed;
		gboolean duplicate;

		if (entry->row != MAINWIN_MENU_ROW_ITEM || !entry->accel)
			continue;
		parsed = gtk_accelerator_parse(entry->accel, &key, &mods);
		g_assert_true(parsed);
		binding = g_strdup_printf("%u:%u", key, (guint) mods);
		duplicate = g_hash_table_contains(seen, binding);
		g_assert_false(duplicate);
		g_hash_table_add(seen, binding);
	}
	g_hash_table_destroy(seen);
}

static void test_radio_groups_are_consistent(void)
{
	const MainwinMenuEntry *entries;
	GHashTable *groups;
	gsize count, i, j;

	entries = mainwin_menu_table(&count);
	groups = g_hash_table_new(g_str_hash, g_str_equal);
	for (i = 0; i < count; i++)
	{
		const MainwinMenuEntry *entry = &entries[i];

		if (entry->row != MAINWIN_MENU_ROW_ITEM ||
		    entry->kind != MAINWIN_MENU_KIND_RADIO ||
		    g_hash_table_contains(groups, entry->id))
			continue;
		g_hash_table_add(groups, (gpointer) entry->id);
		gint lowest = G_MAXINT;
		gint highest = G_MININT;
		gint total = 0;

		for (j = 0; j < count; j++)
		{
			const MainwinMenuEntry *peer = &entries[j];

			if (peer->row != MAINWIN_MENU_ROW_ITEM ||
			    g_strcmp0(peer->id, entry->id))
				continue;
			g_assert_cmpint(peer->kind, ==,
					MAINWIN_MENU_KIND_RADIO);
			g_assert_cmpint(peer->menu, ==, entry->menu);
			g_assert_true(peer->value == entry->value);
			g_assert_cmpint(peer->base, ==, entry->base);
			lowest = MIN(lowest, peer->item);
			highest = MAX(highest, peer->item);
			total++;
		}
		g_assert_cmpint(lowest, ==, entry->base);
		g_assert_cmpint(highest - lowest + 1, ==, total);
	}
	g_hash_table_destroy(groups);
}

static const MainwinMenuEntry *require_entry(const gchar * id)
{
	const MainwinMenuEntry *entry = mainwin_menu_find(id);

	g_assert_nonnull(entry);
	return entry;
}

static void test_config_seeds_initial_state(void)
{
	const MainwinMenuEntry *entry;
	gint state;

	entry = require_entry("opt-repeat");
	cfg.repeat = TRUE;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, 1);
	cfg.repeat = FALSE;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, 0);

	entry = require_entry("opt-double-size");
	cfg.skin_enlarge = TRUE;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, 1);
	cfg.skin_enlarge = FALSE;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, 0);

	entry = require_entry("gen-show-main");
	cfg.player_visible = TRUE;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, 1);
	cfg.player_visible = FALSE;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, 0);

	entry = require_entry("opt-timer");
	cfg.timer_mode = TIMER_REMAINING;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, MAINWIN_OPT_TREMAINING);
	cfg.timer_mode = TIMER_ELAPSED;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, MAINWIN_OPT_TELAPSED);

	entry = require_entry("vis-analyzer-mode");
	cfg.analyzer_mode = 2;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, MAINWIN_VIS_ANALYZER_NORMAL + 2);
	cfg.analyzer_mode = 0;

	entry = require_entry("vis-analyzer-type");
	cfg.analyzer_type = 1;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, MAINWIN_VIS_ANALYZER_LINES + 1);
	cfg.analyzer_type = 0;

	entry = require_entry("vis-refresh");
	cfg.vis_refresh = 3;
	state = mainwin_menu_entry_state(entry);
	g_assert_cmpint(state, ==, MAINWIN_VIS_REFRESH_FULL + 3);
	cfg.vis_refresh = 0;
}

static void test_size_toggle_tracks_baseline(void)
{
	const MainwinMenuEntry *entry = require_entry("opt-double-size");

	cfg.skin_baseline_scale = 1;
	g_assert_cmpstr(mainwin_menu_entry_label(entry), ==, "Double size");
	g_assert_true(mainwin_menu_entry_enabled(entry));

	cfg.skin_baseline_scale = 2;
	g_assert_cmpstr(mainwin_menu_entry_label(entry), ==, "Triple size");
	g_assert_true(mainwin_menu_entry_enabled(entry));

	cfg.skin_baseline_scale = 3;
	g_assert_cmpstr(mainwin_menu_entry_label(entry), ==, "Maximum size");
	g_assert_false(mainwin_menu_entry_enabled(entry));
	cfg.skin_baseline_scale = 1;
}

static void test_bring_windows_into_view_entry(void)
{
	const MainwinMenuEntry *entry = require_entry("gen-bring-into-view");

	g_assert_cmpstr(entry->label, ==, "Bring windows into view");
	g_assert_cmpstr(entry->accel, ==, "<Control><Shift>B");
	g_assert_cmpint(entry->kind, ==, MAINWIN_MENU_KIND_PLAIN);
	g_assert_cmpint(entry->menu, ==, MAINWIN_MENU_GENERAL);
	g_assert_null(entry->value);
	g_assert_cmpint(entry->item, ==, MAINWIN_GENERAL_BRING_INTO_VIEW);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/menu-declaration/rows-are-well-formed",
			test_rows_are_well_formed);
	g_test_add_func("/menu-declaration/bring-windows-into-view",
			test_bring_windows_into_view_entry);
	g_test_add_func("/menu-declaration/accelerators-are-unique",
			test_accelerators_are_unique);
	g_test_add_func("/menu-declaration/radio-groups-are-consistent",
			test_radio_groups_are_consistent);
	g_test_add_func("/menu-declaration/config-seeds-initial-state",
			test_config_seeds_initial_state);
	g_test_add_func("/menu-declaration/size-toggle-tracks-baseline",
			test_size_toggle_tracks_baseline);

	return g_test_run();
}
