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

#include <string.h>

#include <glib/gstdio.h>

#include "../xmms/eq_presets.h"

/*
 * Second home for eq preset store tests: test-eq-preset-groups.c sits
 * at the 500-line cap, so new cases and the pure helper unit tests
 * split off here.
 */

static gchar *test_home;

static gchar *preset_path(const gchar * name)
{
	return g_build_filename(test_home, ".xmms", name, NULL);
}

static void remove_preset_file(void)
{
	gchar *path = preset_path("eq.preset");

	g_remove(path);
	g_free(path);
}

static void assert_group(const EqPreset * preset, const gchar * group)
{
	if (group)
		g_assert_cmpstr(preset->group, ==, group);
	else
		g_assert_null(preset->group);
}

static void free_groups(GList * groups)
{
	g_list_free_full(groups, g_free);
}

static gchar *read_preset_file(void)
{
	gchar *path, *content = NULL;
	gboolean ok;

	path = preset_path("eq.preset");
	ok = g_file_get_contents(path, &content, NULL, NULL);
	g_free(path);
	if (!ok)
	{
		g_free(content);
		content = NULL;
	}

	return content;
}

static void values(gfloat bands[EQP_BANDS])
{
	gint i;

	for (i = 0; i < EQP_BANDS; i++)
		bands[i] = 12.0f - i * 2.4f;
}

static void test_group_aware_save_writes_marker(void)
{
	EqPresetStore *store;
	gchar *content, *marker, *format, *sections;
	gfloat bands[EQP_BANDS];

	values(bands);
	remove_preset_file();
	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Rock", 1.0f, bands);
	eqp_store_free(store);

	content = read_preset_file();
	g_assert_nonnull(content);
	marker = strstr(content, "Grouped=1");
	format = strstr(content, "GainFormat=db-v1");
	sections = strstr(content, "[Rock]");
	g_assert_nonnull(marker);
	g_assert_nonnull(format);
	g_assert_nonnull(sections);
	g_assert_true(marker < sections);
	g_assert_true(format < sections);
	g_free(content);
}

static void test_dissolved_winamp_stays_dissolved(void)
{
	EqPresetStore *store;
	EqPreset *preset;
	gfloat bands[EQP_BANDS];

	values(bands);
	remove_preset_file();
	store = eqp_store_new();
	eqp_store_load(store);
	assert_group(eqp_store_find(store, FALSE, "Rock"), "Winamp");
	eqp_store_save(store, FALSE, "Extra", 5.0f, bands);
	eqp_store_dissolve_group(store, "Winamp");
	assert_group(eqp_store_find(store, FALSE, "Rock"), NULL);
	eqp_store_free(store);

	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(preset);
	assert_group(preset, NULL);
	preset = eqp_store_find(store, FALSE, "Pop");
	g_assert_nonnull(preset);
	assert_group(preset, NULL);
	eqp_store_free(store);
}

static void test_group_name_for_file(void)
{
	gchar *name;

	name = eqp_group_name_for_file("presets.eqf");
	g_assert_cmpstr(name, ==, "presets");
	g_free(name);

	name = eqp_group_name_for_file("/x/y/My.EQF");
	g_assert_cmpstr(name, ==, "My");
	g_free(name);

	name = eqp_group_name_for_file("noext");
	g_assert_cmpstr(name, ==, "noext");
	g_free(name);
}

static void test_track_preset_path_appends_extension(void)
{
	gchar *path = eqp_track_preset_path("song.mp3", "preset");

	g_assert_cmpstr(path, ==, "song.mp3.preset");
	g_free(path);
}

static void test_directory_preset_path_joins_default_file(void)
{
	gchar *path = eqp_directory_preset_path("/a/b/song.mp3",
						"dir_default.preset");

	g_assert_cmpstr(path, ==, "/a/b/dir_default.preset");
	g_free(path);
}

static void test_track_is_local_rejects_urls(void)
{
	g_assert_true(eqp_track_is_local("/a/b.mp3"));
	g_assert_false(eqp_track_is_local("http://x/y"));
	g_assert_false(eqp_track_is_local(NULL));
}

static void test_curve_matches_tolerance(void)
{
	gfloat a[EQP_BANDS] = { 0 }, b[EQP_BANDS] = { 0 };

	g_assert_true(eqp_curve_matches(0.0f, a, 0.0009f, a));
	g_assert_false(eqp_curve_matches(0.0f, a, 0.0011f, a));
	g_assert_true(eqp_curve_matches(0.0f, a, 0.0f, b));
	b[4] = 0.0009f;
	g_assert_true(eqp_curve_matches(0.0f, a, 0.0f, b));
	b[4] = 0.0011f;
	g_assert_false(eqp_curve_matches(0.0f, a, 0.0f, b));
	a[4] = 0.0f / 0.0f;
	g_assert_false(eqp_curve_matches(0.0f, a, 0.0f, b));
}

static void test_group_matches(void)
{
	EqPreset preset;

	memset(&preset, 0, sizeof (preset));
	preset.name = (gchar *) "Rock";
	preset.group = (gchar *) "Mine";

	g_assert_true(eqp_group_matches(&preset, "Mine"));
	g_assert_true(eqp_group_matches(&preset, "MINE"));
	g_assert_false(eqp_group_matches(&preset, "Other"));
	preset.group = NULL;
	g_assert_false(eqp_group_matches(&preset, "Mine"));
}

static void test_rename_group_case_only_relabels(void)
{
	EqPresetStore *store;
	GList *groups;
	EqPreset *preset;
	gfloat bands[EQP_BANDS];

	values(bands);
	remove_preset_file();
	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Rock", 1.0f, bands);
	eqp_store_save(store, FALSE, "Jazz", 2.0f, bands);
	eqp_store_save(store, FALSE, "Blues", 3.0f, bands);
	eqp_store_set_group(store, "Rock", "Mine");
	eqp_store_set_group(store, "Jazz", "Mine");
	eqp_store_set_group(store, "Blues", "Other");

	g_assert_false(eqp_store_rename_group(store, "Mine", "Other"));

	g_assert_true(eqp_store_rename_group(store, "Mine", "MINE"));
	preset = eqp_store_find(store, FALSE, "Rock");
	assert_group(preset, "MINE");
	preset = eqp_store_find(store, FALSE, "Jazz");
	assert_group(preset, "MINE");
	preset = eqp_store_find(store, FALSE, "Blues");
	assert_group(preset, "Other");

	eqp_store_free(store);
	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	assert_group(preset, "MINE");
	preset = eqp_store_find(store, FALSE, "Jazz");
	assert_group(preset, "MINE");
	groups = eqp_store_groups(store);
	g_assert_cmpint(g_list_length(groups), ==, 2);
	g_assert_cmpstr(groups->data, ==, "MINE");
	g_assert_cmpstr(g_list_next(groups)->data, ==, "Other");
	free_groups(groups);

	eqp_store_free(store);
}

static void cleanup_home(void)
{
	gchar *path;

	remove_preset_file();
	path = preset_path("eq.auto_preset");
	g_remove(path);
	g_free(path);
	path = preset_path("eq.preset.pre-db-v1.bak");
	g_remove(path);
	g_free(path);
	path = preset_path("eq.auto_preset.pre-db-v1.bak");
	g_remove(path);
	g_free(path);
	path = g_build_filename(test_home, ".xmms", NULL);
	g_rmdir(path);
	g_free(path);
	g_rmdir(test_home);
	g_free(test_home);
	test_home = NULL;
}

int main(int argc, char **argv)
{
	GError *error = NULL;
	gchar *dir;
	int ret;

	dir = g_dir_make_tmp("xmms-eq-helpers-XXXXXX", &error);
	if (error)
	{
		g_printerr("cannot create temporary home: %s\n", error->message);
		g_error_free(error);
		g_free(dir);
		return 1;
	}
	g_setenv("HOME", dir, TRUE);
	if (g_strcmp0(g_get_home_dir(), dir))
	{
		g_printerr("SKIP: HOME=%s is not the temporary directory\n",
			   g_get_home_dir());
		g_rmdir(dir);
		g_free(dir);
		return 0;
	}
	{
		gchar *xmms_dir = g_build_filename(dir, ".xmms", NULL);

		g_mkdir_with_parents(xmms_dir, 0700);
		g_free(xmms_dir);
	}
	test_home = dir;

	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/eq-preset-helpers/group-name-for-file",
			test_group_name_for_file);
	g_test_add_func("/eq-preset-helpers/track-preset-path",
			test_track_preset_path_appends_extension);
	g_test_add_func("/eq-preset-helpers/directory-preset-path",
			test_directory_preset_path_joins_default_file);
	g_test_add_func("/eq-preset-helpers/track-is-local",
			test_track_is_local_rejects_urls);
	g_test_add_func("/eq-preset-helpers/group-matches",
			test_group_matches);
	g_test_add_func("/eq-preset-helpers/curve-matches-tolerance",
			test_curve_matches_tolerance);
	g_test_add_func("/eq-preset-helpers/group-aware-save-writes-marker",
			test_group_aware_save_writes_marker);
	g_test_add_func("/eq-preset-helpers/dissolved-winamp-stays-dissolved",
			test_dissolved_winamp_stays_dissolved);
	g_test_add_func("/eq-preset-helpers/rename-group-case-only",
			test_rename_group_case_only_relabels);

	ret = g_test_run();

	cleanup_home();
	return ret;
}
