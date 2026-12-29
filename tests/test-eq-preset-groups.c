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

#include "../xmms/eq_gain.h"
#include "../xmms/eq_presets.h"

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

static gboolean write_preset_file(const gchar * content)
{
	gchar *path;
	gboolean ok;

	path = preset_path("eq.preset");
	ok = g_file_set_contents(path, content, -1, NULL);
	g_free(path);

	return ok;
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

static const gchar rock_pop_curves[] =
	"[Presets]\n"
	"Preset0=Rock\n"
	"Preset1=Pop\n"
	"\n"
	"[Rock]\n"
	"Preamp=0\n"
	"Band0=8\n"
	"Band1=4.8\n"
	"Band2=-5.6\n"
	"Band3=-8\n"
	"Band4=-3.2\n"
	"Band5=4\n"
	"Band6=8.8\n"
	"Band7=11.2\n"
	"Band8=11.2\n"
	"Band9=11.2\n"
	"\n"
	"[Pop]\n"
	"Preamp=0\n"
	"Band0=-1.6\n"
	"Band1=4.8\n"
	"Band2=7.2\n"
	"Band3=8\n"
	"Band4=5.6\n"
	"Band5=0\n"
	"Band6=-2.4\n"
	"Band7=-2.4\n"
	"Band8=-1.6\n"
	"Band9=-1.6\n"
	"\n";

static const gchar rock_mine[] =
	"[Presets]\n"
	"Preset0=Rock\n"
	"\n"
	"[Rock]\n"
	"Preamp=0\n"
	"Group=Mine\n"
	"Band0=8\n"
	"Band1=4.8\n"
	"Band2=-5.6\n"
	"Band3=-8\n"
	"Band4=-3.2\n"
	"Band5=4\n"
	"Band6=8.8\n"
	"Band7=11.2\n"
	"Band8=11.2\n"
	"Band9=11.2\n"
	"\n";

static void test_classic_seed_curves_join_winamp_group(void)
{
	EqPresetStore *store;
	EqPreset *preset;
	gfloat expected;

	g_assert_true(eq_gain_legacy_to_db(8.0, &expected));
	g_assert_true(write_preset_file(rock_pop_curves));
	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(preset);
	assert_group(preset, "Winamp");
	g_assert_cmpfloat(preset->bands[0], ==, expected);
	preset = eqp_store_find(store, FALSE, "Pop");
	g_assert_nonnull(preset);
	assert_group(preset, "Winamp");
	g_assert_cmpfloat(preset->bands[5], ==, 0.0f);
	eqp_store_free(store);
}

static gchar *replace_text(const gchar * source, const gchar * from,
			   const gchar * to)
{
	const gchar *hit = strstr(source, from);

	g_assert_nonnull(hit);
	return g_strdup_printf("%.*s%s%s", (gint) (hit - source), source, to,
			       hit + strlen(from));
}

static void test_historical_tolerance_separate(void)
{
	EqPresetStore *store;
	EqPreset *preset;
	gchar *content, *next;
	content = replace_text(rock_pop_curves, "Band0=8\n", "Band0=8.005\n");
	next = replace_text(content, "Band0=-1.6\n", "Band0=-1.58\n");
	g_free(content);
	g_assert_true(write_preset_file(next));
	g_free(next);
	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(preset);
	assert_group(preset, "Winamp");
	preset = eqp_store_find(store, FALSE, "Pop");
	g_assert_nonnull(preset);
	assert_group(preset, NULL);
	g_assert_cmpfloat_with_epsilon(preset->bands[0], (gfloat) (-1.58 * EQ_GAIN_DB_PER_LEGACY), 1e-5f);
	eqp_store_free(store);
}

static void test_tweaked_classic_stays_ungrouped(void)
{
	gchar *content, *hit;
	EqPresetStore *store;
	EqPreset *preset;
	gfloat expected;

	g_assert_true(eq_gain_legacy_to_db(9.0, &expected));
	content = g_strdup(rock_pop_curves);
	hit = strstr(content, "Band0=8\n");
	g_assert_nonnull(hit);
	hit[6] = '9';
	g_assert_true(write_preset_file(content));
	g_free(content);

	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(preset);
	assert_group(preset, NULL);
	g_assert_cmpfloat(preset->bands[0], ==, expected);
	preset = eqp_store_find(store, FALSE, "Pop");
	g_assert_nonnull(preset);
	assert_group(preset, "Winamp");
	eqp_store_free(store);
}

static void test_stored_group_wins_over_seed(void)
{
	EqPresetStore *store;
	EqPreset *preset;

	g_assert_true(write_preset_file(rock_mine));
	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(preset);
	assert_group(preset, "Mine");
	eqp_store_free(store);
}

static void test_group_survives_round_trip(void)
{
	EqPresetStore *store;
	const gchar *hit;
	EqPreset *preset;
	gchar *content;
	gfloat bands[EQP_BANDS];
	gint count;

	values(bands);
	remove_preset_file();
	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Rock", 1.0f, bands);
	eqp_store_save(store, FALSE, "Jazz", 2.0f, bands);
	eqp_store_set_group(store, "Rock", "Mine");
	g_assert_true(eqp_store_flush(store));

	content = read_preset_file();
	g_assert_nonnull(content);
	hit = content;
	count = 0;
	while ((hit = strstr(hit, "Group=")))
	{
		count++;
		hit++;
	}
	g_assert_cmpint(count, ==, 1);
	g_assert_nonnull(strstr(content, "Group=Mine"));
	g_free(content);

	eqp_store_free(store);
	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(preset);
	assert_group(preset, "Mine");
	preset = eqp_store_find(store, FALSE, "Jazz");
	g_assert_nonnull(preset);
	assert_group(preset, NULL);
	eqp_store_free(store);
}

static void test_seed_lands_in_winamp_group(void)
{
	static const gchar *const names[] = {
		"Classical", "Club", "Dance", "Full Bass & Treble",
		"Full Bass", "Full Treble", "Laptop Speakers/Headphones",
		"Large Hall", "Live", "Party", "Pop", "Reggae", "Rock",
		"Ska", "Soft Rock", "Soft", "Techno"
	};
	EqPresetStore *store;
	const GList *list;
	GList *groups;
	GList *node;
	gchar *content;
	const gchar *hit;
	gfloat bands[EQP_BANDS];
	gint count;
	gint i;

	remove_preset_file();
	store = eqp_store_new();
	eqp_store_load(store);
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==,
			(gint) G_N_ELEMENTS(names));
	for (node = (GList *) list, i = 0; node; node = g_list_next(node), i++)
	{
		EqPreset *preset = node->data;

		g_assert_cmpstr(preset->name, ==, names[i]);
		assert_group(preset, "Winamp");
	}
	groups = eqp_store_groups(store);
	g_assert_cmpint(g_list_length(groups), ==, 1);
	g_assert_cmpstr(groups->data, ==, "Winamp");
	free_groups(groups);

	values(bands);
	eqp_store_save(store, FALSE, "Extra", 5.0f, bands);
	g_assert_true(eqp_store_flush(store));
	content = read_preset_file();
	hit = content;
	count = 0;
	while ((hit = strstr(hit, "Group=Winamp")))
	{
		count++;
		hit++;
	}
	g_assert_cmpint(count, ==, (gint) G_N_ELEMENTS(names));
	g_free(content);

	eqp_store_free(store);
}

static void test_rename_group_relabels_and_persists(void)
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
	eqp_store_set_group(store, "Blues", "Yours");

	g_assert_true(eqp_store_rename_group(store, "Mine", "Ours"));
	preset = eqp_store_find(store, FALSE, "Rock");
	assert_group(preset, "Ours");
	preset = eqp_store_find(store, FALSE, "Jazz");
	assert_group(preset, "Ours");
	preset = eqp_store_find(store, FALSE, "Blues");
	assert_group(preset, "Yours");

	eqp_store_free(store);
	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	assert_group(preset, "Ours");
	preset = eqp_store_find(store, FALSE, "Jazz");
	assert_group(preset, "Ours");

	groups = eqp_store_groups(store);
	g_assert_cmpint(g_list_length(groups), ==, 2);
	g_assert_cmpstr(groups->data, ==, "Ours");
	g_assert_cmpstr(g_list_next(groups)->data, ==, "Yours");
	free_groups(groups);

	g_assert_false(eqp_store_rename_group(store, "Ours", "Yours"));
	preset = eqp_store_find(store, FALSE, "Rock");
	assert_group(preset, "Ours");
	g_assert_false(eqp_store_rename_group(store, "Nope", "X"));
	g_assert_false(eqp_store_rename_group(store, "Ours", ""));

	eqp_store_free(store);
}

static void test_dissolve_group_ungroups_members(void)
{
	EqPresetStore *store;
	GList *groups;
	EqPreset *preset;
	gchar *content;
	gfloat bands[EQP_BANDS];

	values(bands);
	remove_preset_file();
	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Rock", 1.0f, bands);
	eqp_store_save(store, FALSE, "Jazz", 2.0f, bands);
	eqp_store_set_group(store, "Rock", "Mine");
	eqp_store_set_group(store, "Jazz", "Mine");

	eqp_store_dissolve_group(store, "Mine");
	preset = eqp_store_find(store, FALSE, "Rock");
	assert_group(preset, NULL);
	preset = eqp_store_find(store, FALSE, "Jazz");
	assert_group(preset, NULL);
	groups = eqp_store_groups(store);
	g_assert_null(groups);
	g_assert_true(eqp_store_flush(store));

	content = read_preset_file();
	g_assert_nonnull(content);
	g_assert_null(strstr(content, "Group="));
	g_free(content);

	eqp_store_free(store);
	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	assert_group(preset, NULL);

	eqp_store_set_group(store, "Rock", "Mine");
	eqp_store_set_group(store, "Rock", "");
	assert_group(eqp_store_find(store, FALSE, "Rock"), NULL);
	eqp_store_set_group(store, "Rock", "Mine");
	eqp_store_set_group(store, "Rock", NULL);
	assert_group(eqp_store_find(store, FALSE, "Rock"), NULL);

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

	dir = g_dir_make_tmp("xmms-eq-groups-XXXXXX", &error);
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

	g_test_add_func("/eq-preset-groups/seed-winamp-group",
			test_seed_lands_in_winamp_group);
	g_test_add_func("/eq-preset-groups/classic-seed-curves-join-winamp",
			test_classic_seed_curves_join_winamp_group);
	g_test_add_func("/eq-preset-groups/historical-tolerance-separate",
			test_historical_tolerance_separate);
	g_test_add_func("/eq-preset-groups/tweaked-classic-stays-ungrouped",
			test_tweaked_classic_stays_ungrouped);
	g_test_add_func("/eq-preset-groups/stored-group-wins",
			test_stored_group_wins_over_seed);
	g_test_add_func("/eq-preset-groups/group-survives-round-trip",
			test_group_survives_round_trip);
	g_test_add_func("/eq-preset-groups/rename-group",
			test_rename_group_relabels_and_persists);
	g_test_add_func("/eq-preset-groups/dissolve-group",
			test_dissolve_group_ungroups_members);

	ret = g_test_run();

	cleanup_home();
	return ret;
}
