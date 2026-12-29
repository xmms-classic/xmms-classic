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

#if defined(__GLIBC__)
#include <malloc.h>
#endif

#include <glib/gstdio.h>

#include "../xmms/eq_gain.h"
#include "../xmms/eq_presets.h"

static gchar *test_home;

static void reset_user_files(void)
{
	static const gchar *const files[] = {
		"eq.preset", "eq.auto_preset",
		"eq.preset.pre-db-v1.bak",
		"eq.auto_preset.pre-db-v1.bak", "partial.preset"
	};
	gchar *path;
	gint i;

	for (i = 0; i < (gint) G_N_ELEMENTS(files); i++)
	{
		path = g_build_filename(test_home, ".xmms", files[i], NULL);
		g_remove(path);
		g_free(path);
	}
}

static gboolean allocations_are_perturbed(void)
{
	guchar *probe = g_malloc(sizeof (EqPreset));
	gboolean perturbed = FALSE;
	gsize i;

	for (i = 0; i < sizeof (EqPreset); i++)
		perturbed |= probe[i] != 0;

	g_free(probe);
	return perturbed;
}

static void assert_preset(const EqPreset * preset, const gchar * name,
			  gfloat preamp, const gfloat bands[EQP_BANDS])
{
	gint i;

	g_assert_cmpstr(preset->name, ==, name);
	g_assert_cmpfloat(preset->preamp, ==, preamp);
	for (i = 0; i < EQP_BANDS; i++)
		g_assert_cmpfloat(preset->bands[i], ==, bands[i]);
}

static void test_incomplete_preset_file_neutralizes_missing_fields(void)
{
	EqPresetStore *store;
	const GList *list;
	EqPreset *preset;
	gchar *path;
	gfloat half[EQP_BANDS] = { 0 };
	gfloat half_preamp;
	gfloat no_preamp[EQP_BANDS] = { 0.0f, -2.0f };
	gfloat auto_bands[EQP_BANDS] = { 0 };
	gboolean ok;

	reset_user_files();
	auto_bands[9] = 1.0f;

	if (!allocations_are_perturbed())
	{
		g_test_skip("malloc does not honour M_PERTURB");
		return;
	}

	g_assert_true(eq_gain_legacy_to_db(3.0, &half_preamp));
	g_assert_true(eq_gain_legacy_to_db(6.0, &half[0]));
	g_assert_true(eq_gain_legacy_to_db(-2.0, &no_preamp[1]));
	g_assert_true(eq_gain_legacy_to_db(1.0, &auto_bands[9]));
	(void) half_preamp;
	path = g_build_filename(test_home, ".xmms", "eq.preset", NULL);
	ok = g_file_set_contents(path, "[Presets]\nPreset0=Half\n"
				 "Preset1=NoPreamp\n\n[Half]\nPreamp=3\n"
				 "Band0=6\n\n[NoPreamp]\nBand1=-2\n", -1,
				 NULL);
	g_assert_true(ok);
	g_free(path);

	path = g_build_filename(test_home, ".xmms", "eq.auto_preset", NULL);
	ok = g_file_set_contents(path, "[Presets]\nPreset0=Auto\n"
				 "\n[Auto]\nBand9=1\n", -1, NULL);
	g_assert_true(ok);
	g_free(path);

	store = eqp_store_new();
	eqp_store_load(store);

	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 2);
	preset = list->data;
	assert_preset(preset, "Half", half_preamp, half);
	preset = list->next->data;
	assert_preset(preset, "NoPreamp", 0.0f, no_preamp);

	list = eqp_store_list(store, TRUE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 1);
	preset = list->data;
	assert_preset(preset, "Auto", 0.0f, auto_bands);

	eqp_store_free(store);
}


static void write_user_file(const gchar *name, const gchar *contents)
{
	gchar *path = g_build_filename(test_home, ".xmms", name, NULL);
	gboolean ok = g_file_set_contents(path, contents, -1, NULL);

	g_assert_true(ok);
	g_free(path);
}

static gchar *read_user_file(const gchar *name)
{
	gchar *path = g_build_filename(test_home, ".xmms", name, NULL);
	gchar *contents = NULL;
	gboolean ok = g_file_get_contents(path, &contents, NULL, NULL);

	g_assert_true(ok);
	g_free(path);
	return contents;
}

static void test_damaged_store_recovers_and_blocks_automatic_write(void)
{
	EqPresetStore *store;
	const GList *list;
	EqPreset *preset;
	gchar *before, *after, *backup, *path;
	gfloat expected;
	gboolean exists;
	gint i;

	reset_user_files();
	g_assert_true(eq_gain_legacy_to_db(5.0, &expected));
	write_user_file("eq.preset",
			"[Presets]\nPreset0=Good\nPreset1=Bad\n\n"
			"[Good]\nPreamp=0\nBand0=5\n\n"
			"[Bad]\nPreamp=0\nBand0=nan\n");
	before = read_user_file("eq.preset");
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Ignoring damaged equalizer preset*");
	G_GNUC_END_IGNORE_DEPRECATIONS
	store = eqp_store_new();
	eqp_store_load(store);
	g_test_assert_expected_messages();
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 1);
	preset = list->data;
	g_assert_cmpstr(preset->name, ==, "Good");
	for (i = 0; i < EQP_BANDS; i++)
		g_assert_cmpfloat(preset->bands[i],
				  ==, (i == 0) ? expected : 0.0f);
	eqp_store_free(store);
	after = read_user_file("eq.preset");
	g_assert_cmpstr(after, ==, before);
	backup = g_build_filename(test_home, ".xmms",
				  "eq.preset.pre-db-v1.bak", NULL);
	exists = g_file_test(backup, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
	g_free(backup);
	g_free(after);
	g_free(before);
	path = g_build_filename(test_home, ".xmms", "eq.preset", NULL);
	g_remove(path);
	g_free(path);
}

static void test_future_store_is_preserved(void)
{
	EqPresetStore *store;
	gchar *before, *after, *path;

	reset_user_files();
	write_user_file("eq.preset",
			"[Presets]\nPreset0=Future\nGainFormat=db-v2\n\n"
			"[Future]\nPreamp=1\nBand0=2\n");
	before = read_user_file("eq.preset");
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*unsupported gain format 'db-v2'*");
	G_GNUC_END_IGNORE_DEPRECATIONS
	store = eqp_store_new();
	eqp_store_load(store);
	g_test_assert_expected_messages();
	g_assert_null(eqp_store_list(store, FALSE));
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Preserving equalizer preset store*");
	eqp_store_commit(store);
	g_test_assert_expected_messages();
	g_assert_true(eqp_store_flush(store));
	eqp_store_free(store);
	after = read_user_file("eq.preset");
	g_assert_cmpstr(after, ==, before);
	g_free(after);
	g_free(before);
	path = g_build_filename(test_home, ".xmms", "eq.preset", NULL);
	g_remove(path);
	g_free(path);
}

static void test_standalone_partial_and_invalid(void)
{
	gfloat preamp = 1.5f, bands[EQP_BANDS];
	gfloat expected;
	gchar *path;
	gint i;

	reset_user_files();
	for (i = 0; i < EQP_BANDS; i++)
		bands[i] = -3.0f;
	path = g_build_filename(test_home, ".xmms", "partial.preset", NULL);
	{
		gboolean written = g_file_set_contents(path,
			"[Equalizer preset]\nGainFormat=db-v1\nBand2=4.25\n",
			-1, NULL);

		g_assert_true(written);
	}
	g_assert_true(eqp_read_xmms_preset_file(path, &preamp, bands));
	g_assert_cmpfloat(preamp, ==, 1.5f);
	g_assert_cmpfloat(bands[0], ==, -3.0f);
	g_assert_cmpfloat(bands[2], ==, 4.25f);
	{
		gboolean written = g_file_set_contents(path,
			"[Equalizer preset]\nGainFormat=db-v1\nBand2=bad\n",
			-1, NULL);

		g_assert_true(written);
	}
	preamp = 2.5f;
	bands[3] = 7.0f;
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Ignoring invalid equalizer preset Band2*");
	g_assert_false(eqp_read_xmms_preset_file(path, &preamp, bands));
	g_test_assert_expected_messages();
	g_assert_cmpfloat(preamp, ==, 2.5f);
	g_assert_cmpfloat(bands[3], ==, 7.0f);
	g_assert_cmpfloat(bands[2], ==, 4.25f);
	g_assert_true(eq_gain_legacy_to_db(7.0, &expected));
	{
		gboolean written = g_file_set_contents(path,
			"[Equalizer preset]\nPreamp=7\n", -1, NULL);

		g_assert_true(written);
	}
	g_assert_true(eqp_read_xmms_preset_file(path, &preamp, bands));
	g_assert_cmpfloat(preamp, ==, expected);
	g_assert_cmpfloat(bands[3], ==, 7.0f);
	g_remove(path);
	g_free(path);
}

static void test_auto_load_continues_after_empty_or_invalid(void)
{
	EqPresetStore *store;
	gchar *dir, *track, *path;
	gfloat preamp = 99.0f, bands[EQP_BANDS], bands_in[EQP_BANDS];
	gboolean ok;
	gint i;

	reset_user_files();
	for (i = 0; i < EQP_BANDS; i++)
	{
		bands[i] = 1.0f + i * 0.5f;
		bands_in[i] = -5.0f;
	}
	dir = g_dir_make_tmp("xmms-eq-autoload-XXXXXX", NULL);
	g_assert_nonnull(dir);
	track = g_build_filename(dir, "song.mp3", NULL);
	path = g_strdup_printf("%s.preset", track);
	{
		gboolean written = g_file_set_contents(path, "", 0, NULL);

		g_assert_true(written);
	}
	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Default", 2.25f, bands);
	g_assert_true(eqp_store_flush(store));
	ok = eqp_store_load_auto(store, track, "preset", "missing.preset",
				 &preamp, bands_in);
	g_assert_true(ok);
	g_assert_cmpfloat(preamp, ==, 2.25f);
	g_assert_cmpfloat(bands_in[0], ==, 1.0f);
	{
		gboolean written = g_file_set_contents(path,
			"[Equalizer preset]\nPreamp=nan\n", -1, NULL);

		g_assert_true(written);
	}
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Ignoring invalid equalizer preset Preamp*");
	ok = eqp_store_load_auto(store, track, "preset", "missing.preset",
				 &preamp, bands_in);
	g_test_assert_expected_messages();
	g_assert_true(ok);
	g_assert_cmpfloat(preamp, ==, 2.25f);
	eqp_store_free(store);
	g_remove(path);
	g_free(path);
	g_free(track);
	g_rmdir(dir);
	g_free(dir);
}

static void cleanup_home(void)
{
	static const gchar *const files[] = {
		"eq.preset", "eq.auto_preset",
		"eq.preset.pre-db-v1.bak",
		"eq.auto_preset.pre-db-v1.bak", "partial.preset"
	};
	gchar *path;
	gint i;

	for (i = 0; i < (gint) G_N_ELEMENTS(files); i++)
	{
		path = g_build_filename(test_home, ".xmms", files[i], NULL);
		g_remove(path);
		g_free(path);
	}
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
	gchar *dir, *xmms_dir;
	int ret;

#if defined(__GLIBC__) && defined(M_PERTURB)
	mallopt(M_PERTURB, 0x5a);
#endif

	dir = g_dir_make_tmp("xmms-eq-partial-XXXXXX", &error);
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
	xmms_dir = g_build_filename(dir, ".xmms", NULL);
	g_mkdir_with_parents(xmms_dir, 0700);
	g_free(xmms_dir);
	test_home = dir;

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/eq-presets/incomplete-file-neutralizes-missing-fields",
			test_incomplete_preset_file_neutralizes_missing_fields);
	g_test_add_func("/eq-presets-incomplete/damaged-store-recovers",
			test_damaged_store_recovers_and_blocks_automatic_write);
	g_test_add_func("/eq-presets-incomplete/future-store-preserved",
			test_future_store_is_preserved);
	g_test_add_func("/eq-presets-incomplete/standalone-partial-invalid",
			test_standalone_partial_and_invalid);
	g_test_add_func("/eq-presets-incomplete/auto-load-fallback",
			test_auto_load_continues_after_empty_or_invalid);

	ret = g_test_run();

	cleanup_home();
	return ret;
}
