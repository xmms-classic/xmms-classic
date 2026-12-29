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
#include "../xmms/eq_presets_internal.h"

static gchar *test_home;

static gchar *preset_path(const gchar * name)
{
	return g_build_filename(test_home, ".xmms", name, NULL);
}

static gboolean write_store(const gchar * name, const gchar * content)
{
	gchar *path = preset_path(name);
	gboolean ok = g_file_set_contents(path, content, -1, NULL);

	g_free(path);
	return ok;
}

static void remove_store_files(void)
{
	static const gchar *const files[] = {
		"eq.preset", "eq.auto_preset",
		"eq.preset.pre-db-v1.bak",
		"eq.auto_preset.pre-db-v1.bak"
	};
	gint i;

	for (i = 0; i < (gint) G_N_ELEMENTS(files); i++)
	{
		gchar *path = preset_path(files[i]);

		g_remove(path);
		g_free(path);
	}
}

typedef struct
{
	const gchar *name;
	guchar bytes[EQP_BANDS];
}
WinampSeed;

static const WinampSeed seeds[] = {
	{"Classical", {31, 31, 31, 31, 31, 31, 44, 44, 44, 48}},
	{"Club", {31, 31, 26, 22, 22, 22, 26, 31, 31, 31}},
	{"Dance", {16, 20, 28, 32, 32, 42, 44, 44, 32, 32}},
	{"Full Bass & Treble", {20, 22, 31, 44, 40, 29, 18, 14, 12, 12}},
	{"Full Bass", {16, 16, 16, 22, 29, 39, 46, 49, 50, 50}},
	{"Full Treble", {48, 48, 48, 39, 27, 14, 6, 6, 6, 4}},
	{"Laptop Speakers/Headphones",
	 {24, 14, 23, 38, 36, 29, 24, 16, 11, 8}},
	{"Large Hall", {15, 15, 22, 22, 31, 40, 40, 40, 31, 31}},
	{"Live", {40, 31, 25, 23, 22, 22, 25, 27, 27, 28}},
	{"Party", {20, 20, 31, 31, 31, 31, 31, 31, 20, 20}},
	{"Pop", {35, 24, 20, 19, 23, 34, 36, 36, 35, 35}},
	{"Reggae", {31, 31, 33, 42, 31, 21, 21, 31, 31, 31}},
	{"Rock", {19, 24, 41, 45, 38, 25, 17, 14, 14, 14}},
	{"Ska", {36, 40, 39, 33, 25, 22, 17, 16, 14, 16}},
	{"Soft Rock", {25, 25, 28, 33, 39, 41, 38, 33, 27, 17}},
	{"Soft", {24, 29, 34, 36, 34, 25, 18, 16, 14, 12}},
	{"Techno", {19, 22, 31, 41, 40, 31, 19, 16, 16, 17}}
};

static void test_winamp_defaults_when_file_missing(void)
{
	EqPresetStore *store;
	const GList *list;
	GList *node;
	gint i, band;

	remove_store_files();
	store = eqp_store_new();
	eqp_store_load(store);
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==,
			(gint) G_N_ELEMENTS(seeds));
	for (node = (GList *) list, i = 0; node; node = g_list_next(node), i++)
	{
		EqPreset *preset = node->data;

		g_assert_cmpstr(preset->name, ==, seeds[i].name);
		g_assert_cmpstr(preset->group, ==, EQP_WINAMP_GROUP);
		g_assert_cmpfloat(preset->preamp, ==, 0.0f);
		for (band = 0; band < EQP_BANDS; band++)
			g_assert_cmpfloat(preset->bands[band], ==,
					  eqp_eqf_decode_byte(seeds[i].bytes[band]));
	}
	g_assert_cmpfloat_with_epsilon(eqp_store_find(store, FALSE, "Pop")
				       ->bands[5], -0.95238095f, 1e-6f);
	g_assert_null(eqp_store_list(store, TRUE));
	eqp_store_free(store);
}

static void test_fresh_store_persists_verified_values(void)
{
	EqPresetStore *store;
	EqPreset *preset;
	gchar *path, *content;
	gboolean ok;

	remove_store_files();
	store = eqp_store_new();
	eqp_store_load(store);
	eqp_store_commit(store);
	g_assert_true(eqp_store_flush(store));
	path = preset_path("eq.preset");
	ok = g_file_get_contents(path, &content, NULL, NULL);
	g_assert_true(ok);
	g_assert_nonnull(strstr(content, "GainFormat=db-v1"));
	g_assert_nonnull(strstr(content, "Grouped=1"));
	g_free(content);
	g_free(path);
	eqp_store_free(store);

	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(preset);
	g_assert_cmpfloat_with_epsilon(preset->bands[0],
				       eqp_eqf_decode_byte(19), 1e-6f);
	eqp_store_free(store);
}

static void test_existing_store_not_overwritten(void)
{
	static const gchar curve[] =
		"[Presets]\n"
		"Preset0=Rock\n"
		"Grouped=1\n"
		"GainFormat=db-v1\n"
		"\n"
		"[Rock]\n"
		"Preamp=1.25\n"
		"Group=Winamp\n"
		"Band0=2.5\n"
		"Band1=3\n"
		"\n";
	EqPresetStore *store;
	const GList *list;
	EqPreset *preset;

	remove_store_files();
	g_assert_true(write_store("eq.preset", curve));
	store = eqp_store_new();
	eqp_store_load(store);
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 1);
	preset = list->data;
	g_assert_cmpstr(preset->name, ==, "Rock");
	g_assert_cmpstr(preset->group, ==, "Winamp");
	g_assert_cmpfloat(preset->preamp, ==, 1.25f);
	g_assert_cmpfloat(preset->bands[0], ==, 2.5f);
	g_assert_cmpfloat(preset->bands[1], ==, 3.0f);
	eqp_store_free(store);
}

static void test_legacy_curves_converted_as_user_data(void)
{
	static const gchar legacy[] =
		"[Presets]\n"
		"Preset0=Pop\n"
		"Preset1=Rock\n"
		"\n"
		"[Pop]\n"
		"Preamp=0\n"
		"Group=Winamp\n"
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
		"\n";
	static const gfloat pop_legacy[EQP_BANDS] =
		{-1.6f, 4.8f, 7.2f, 8.0f, 5.6f, 0.0f, -2.4f, -2.4f, -1.6f, -1.6f};
	EqPresetStore *store;
	const GList *list;
	EqPreset *pop, *rock;
	gfloat expected;
	gint i;

	remove_store_files();
	g_assert_true(write_store("eq.preset", legacy));
	store = eqp_store_new();
	eqp_store_load(store);
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 2);
	pop = eqp_store_find(store, FALSE, "Pop");
	rock = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(pop);
	g_assert_nonnull(rock);
	g_assert_cmpstr(pop->group, ==, "Winamp");
	g_assert_cmpstr(rock->group, ==, "Winamp");
	g_assert_cmpfloat(pop->preamp, ==, 0.0f);
	g_assert_cmpfloat(pop->bands[5], ==, 0.0f);
	for (i = 0; i < EQP_BANDS; i++)
	{
		g_assert_true(eq_gain_legacy_to_db(pop_legacy[i], &expected));
		g_assert_cmpfloat(pop->bands[i], ==, expected);
	}
	g_assert_true(eq_gain_legacy_to_db(8.0f, &expected));
	g_assert_cmpfloat(rock->bands[0], ==, expected);
	g_assert_cmpfloat(rock->bands[0], !=, eqp_eqf_decode_byte(19));
	g_assert_true(eqp_store_flush(store));
	eqp_store_free(store);
}

static void test_deleted_presets_not_reseeded(void)
{
	EqPresetStore *store;
	const GList *list;
	GList *names = NULL, *node;
	gchar *path;
	gboolean exists;

	remove_store_files();
	store = eqp_store_new();
	eqp_store_load(store);
	eqp_store_commit(store);
	g_assert_true(eqp_store_flush(store));
	eqp_store_delete(store, FALSE, "Rock");
	g_assert_true(eqp_store_flush(store));
	eqp_store_free(store);

	store = eqp_store_new();
	eqp_store_load(store);
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==,
			(gint) G_N_ELEMENTS(seeds) - 1);
	g_assert_null(eqp_store_find(store, FALSE, "Rock"));
	for (node = (GList *) list; node; node = g_list_next(node))
		names = g_list_prepend(names,
				       g_strdup(((EqPreset *) node->data)->name));
	for (node = names; node; node = g_list_next(node))
		eqp_store_delete(store, FALSE, node->data);
	g_list_free_full(names, g_free);
	g_assert_true(eqp_store_flush(store));
	eqp_store_free(store);

	store = eqp_store_new();
	eqp_store_load(store);
	g_assert_null(eqp_store_list(store, FALSE));
	eqp_store_free(store);
	path = preset_path("eq.preset");
	exists = g_file_test(path, G_FILE_TEST_IS_REGULAR);
	g_assert_true(exists);
	g_free(path);
}

static void test_edited_preset_preserved(void)
{
	EqPresetStore *store;
	EqPreset *preset;
	gfloat bands[EQP_BANDS];
	gint i;

	for (i = 0; i < EQP_BANDS; i++)
		bands[i] = 0.5f + i * 0.25f;
	remove_store_files();
	store = eqp_store_new();
	eqp_store_load(store);
	eqp_store_save(store, FALSE, "Rock", 1.25f, bands);
	g_assert_true(eqp_store_flush(store));
	eqp_store_free(store);

	store = eqp_store_new();
	eqp_store_load(store);
	g_assert_cmpint(g_list_length((GList *) eqp_store_list(store, FALSE)),
			==, (gint) G_N_ELEMENTS(seeds));
	preset = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(preset);
	g_assert_cmpfloat(preset->preamp, ==, 1.25f);
	for (i = 0; i < EQP_BANDS; i++)
		g_assert_cmpfloat(preset->bands[i], ==, bands[i]);
	eqp_store_free(store);
}

static void cleanup_home(void)
{
	remove_store_files();
	{
		gchar *path = g_build_filename(test_home, ".xmms", NULL);

		g_rmdir(path);
		g_free(path);
	}
	g_rmdir(test_home);
	g_free(test_home);
}

int main(int argc, char **argv)
{
	GError *error = NULL;
	gchar *dir;
	int ret;

	dir = g_dir_make_tmp("xmms-eq-winamp-XXXXXX", &error);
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
	g_test_add_func("/eq-winamp-defaults/missing-file",
			test_winamp_defaults_when_file_missing);
	g_test_add_func("/eq-winamp-defaults/fresh-store-persists",
			test_fresh_store_persists_verified_values);
	g_test_add_func("/eq-winamp-defaults/existing-store-preserved",
			test_existing_store_not_overwritten);
	g_test_add_func("/eq-winamp-defaults/legacy-user-data",
			test_legacy_curves_converted_as_user_data);
	g_test_add_func("/eq-winamp-defaults/deleted-not-reseeded",
			test_deleted_presets_not_reseeded);
	g_test_add_func("/eq-winamp-defaults/edited-preserved",
			test_edited_preset_preserved);

	ret = g_test_run();
	cleanup_home();
	return ret;
}
