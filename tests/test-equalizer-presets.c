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

static void values(gfloat bands[EQP_BANDS])
{
	for (gint i = 0; i < EQP_BANDS; i++)
		bands[i] = 10.0f - i * 2.0f;
}

static void test_preset_save_load_roundtrip(void)
{
	EqPresetStore *store;
	const GList *list;
	EqPreset *preset;
	gfloat bands[EQP_BANDS];
	gchar *path, *content;
	gboolean ok;
	gint i;

	values(bands);
	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Rock", 0.0f, bands);
	g_assert_true(eqp_store_flush(store));

	path = preset_path("eq.preset");
	ok = g_file_get_contents(path, &content, NULL, NULL);
	g_assert_true(ok);
	g_assert_cmpstr(content, ==,
			"[Presets]\n"
			"Preset0=Rock\n"
			"Grouped=1\n"
			"GainFormat=db-v1\n"
			"\n"
			"[Rock]\n"
			"Preamp=0\n"
			"Band0=10\n" "Band1=8\n"
			"Band2=6\n" "Band3=4\n"
			"Band4=2\n" "Band5=0\n"
			"Band6=-2\n" "Band7=-4\n"
			"Band8=-6\n" "Band9=-8\n"
			"\n");
	g_free(content);

	eqp_store_load(store);
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 1);
	preset = list->data;
	g_assert_cmpstr(preset->name, ==, "Rock");
	g_assert_cmpfloat(preset->preamp, ==, 0.0f);
	for (i = 0; i < EQP_BANDS; i++)
		g_assert_cmpfloat(preset->bands[i], ==, 10.0f - i * 2.0f);

	g_free(path);
	eqp_store_free(store);
}
static void test_preset_delete(void)
{
	EqPresetStore *store;
	gfloat bands[EQP_BANDS];
	gchar *path, *content;
	gsize length;
	gboolean ok;
	values(bands);
	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Rock", 0.0f, bands);
	g_assert_true(eqp_store_flush(store));
	eqp_store_delete(store, FALSE, "Rock");
	g_assert_true(eqp_store_flush(store));
	g_assert_null(eqp_store_list(store, FALSE));

	path = preset_path("eq.preset");
	ok = g_file_get_contents(path, &content, &length, NULL);
	g_assert_true(ok);
	g_assert_cmpstr(content, ==,
			"[Presets]\n" "Grouped=1\n"
			"GainFormat=db-v1\n" "\n");
	g_free(content);

	eqp_store_load(store);
	g_assert_null(eqp_store_list(store, FALSE));

	g_free(path);
	eqp_store_free(store);
}
static void test_preset_update_and_append(void)
{
	EqPresetStore *store;
	EqPreset *preset;
	gfloat bands[EQP_BANDS], updated[EQP_BANDS];
	gchar *path, *content;
	gboolean ok;
	gint i;
	values(bands);
	for (i = 0; i < EQP_BANDS; i++)
		updated[i] = 5.0f;

	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Rock", 0.0f, bands);
	eqp_store_save(store, FALSE, "Jazz", 1.0f, bands);
	eqp_store_save(store, FALSE, "rock", -1.0f, updated);
	g_assert_true(eqp_store_flush(store));

	path = preset_path("eq.preset");
	ok = g_file_get_contents(path, &content, NULL, NULL);
	g_assert_true(ok);
	ok = g_str_has_prefix(content, "[Presets]\nPreset0=Rock\nPreset1=Jazz\n");
	g_assert_true(ok);
	g_free(content);

	eqp_store_load(store);
	g_assert_cmpint(g_list_length((GList *) eqp_store_list(store, FALSE)),
			==, 2);
	preset = eqp_store_find(store, FALSE, "ROCK");
	g_assert_nonnull(preset);
	g_assert_cmpfloat(preset->preamp, ==, -1.0f);
	g_assert_cmpfloat(preset->bands[9], ==, 5.0f);

	g_free(path);
	eqp_store_free(store);
}
static void test_delete_unknown_keeps_file(void)
{
	EqPresetStore *store;
	gfloat bands[EQP_BANDS];
	gchar *path, *before, *after;
	gboolean ok;
	values(bands);
	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Rock", 0.0f, bands);
	g_assert_true(eqp_store_flush(store));

	path = preset_path("eq.preset");
	ok = g_file_get_contents(path, &before, NULL, NULL);
	g_assert_true(ok);
	eqp_store_delete(store, FALSE, "Nope");
	g_assert_true(eqp_store_flush(store));
	ok = g_file_get_contents(path, &after, NULL, NULL);
	g_assert_true(ok);
	g_assert_cmpstr(after, ==, before);

	g_free(before);
	g_free(after);
	g_free(path);
	eqp_store_free(store);
}
static void test_write_xmms_preset_file(void)
{
	gchar *path, *content;
	gfloat bands[EQP_BANDS], read_preamp;
	gfloat read_bands[EQP_BANDS];
	gboolean ok;
	gint i;

	values(bands);
	path = g_build_filename(test_home, "preset.out", NULL);
	ok = eqp_write_xmms_preset(path, 0.0f, bands);
	g_assert_true(ok);

	ok = g_file_get_contents(path, &content, NULL, NULL);
	g_assert_true(ok);
	g_assert_cmpstr(content, ==,
			"[Equalizer preset]\n"
			"GainFormat=db-v1\n"
			"Preamp=0\n"
			"Band0=10\n"
			"Band1=8\n"
			"Band2=6\n"
			"Band3=4\n"
			"Band4=2\n"
			"Band5=0\n"
			"Band6=-2\n"
			"Band7=-4\n"
			"Band8=-6\n"
			"Band9=-8\n"
			"\n");
	g_free(content);

	for (i = 0; i < EQP_BANDS; i++)
		read_bands[i] = 25.0f;
	read_preamp = 25.0f;
	ok = eqp_read_xmms_preset_file(path, &read_preamp, read_bands);
	g_assert_true(ok);
	g_assert_cmpfloat(read_preamp, ==, 0.0f);
	for (i = 0; i < EQP_BANDS; i++)
		g_assert_cmpfloat(read_bands[i], ==, 10.0f - i * 2.0f);

	g_free(path);
}
static void test_read_xmms_preset_missing_keys(void)
{
	gchar *path, *content;
	gfloat preamp, bands[EQP_BANDS], expected;
	gboolean ok;
	gint i;

	path = g_build_filename(test_home, "partial.out", NULL);
	content = g_strdup("[Equalizer preset]\nPreamp=7\n\n");
	ok = g_file_set_contents(path, content, -1, NULL);
	g_assert_true(ok);
	g_free(content);

	g_assert_true(eq_gain_legacy_to_db(7.0, &expected));
	preamp = 25.0f;
	for (i = 0; i < EQP_BANDS; i++)
		bands[i] = 25.0f;
	ok = eqp_read_xmms_preset_file(path, &preamp, bands);
	g_assert_true(ok);
	g_assert_cmpfloat(preamp, ==, expected);
	for (i = 0; i < EQP_BANDS; i++)
		g_assert_cmpfloat(bands[i], ==, 25.0f);

	g_free(path);
}
static const gchar eqf_header[] = "Winamp EQ library file v1.1\x1a!--";

static void test_winamp_eqf_import(void)
{
	gchar *path;
	gchar buffer[31 + 257 + 11];
	FILE *file;
	GList *list;
	EqPreset *preset;
	gboolean ok;
	gint i;

	memset(buffer, 0, sizeof (buffer));
	memcpy(buffer, eqf_header, 31);
	memcpy(buffer + 31, "Imported", 8);
	for (i = 0; i < 10; i++)
		buffer[31 + 257 + i] = 32;
	buffer[31 + 257 + 10] = 31;

	path = g_build_filename(test_home, "import.eqf", NULL);
	ok = g_file_set_contents(path, buffer, sizeof (buffer), NULL);
	g_assert_true(ok);

	file = fopen(path, "rb");
	g_assert_nonnull(file);
	list = eqp_import_winamp_eqf(file);
	fclose(file);

	g_assert_cmpint(g_list_length(list), ==, 1);
	preset = list->data;
	g_assert_cmpstr(preset->name, ==, "Imported");
	g_assert_cmpfloat(preset->preamp, ==, 0.0f);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat_with_epsilon(preset->bands[i],
					       -0.19047619f, 1e-6f);

	g_free(preset->name);
	g_free(preset);
	g_list_free(list);
	g_remove(path);
	g_free(path);
}
static void test_winamp_eqf_export(void)
{
	static const guchar expect[11] =
		{ 0, 6, 12, 18, 25, 31, 37, 44, 50, 56, 31 };
	gchar *path;
	gchar *content;
	gsize length;
	gboolean ok;
	gint i;
	gfloat bands[EQP_BANDS];

	for (i = 0; i < EQP_BANDS; i++)
		bands[i] = (31.5f - expect[i]) * 12.0f / 31.5f;

	path = g_build_filename(test_home, "export.eqf", NULL);
	ok = eqp_write_winamp_eqf(path, 0.0f, bands);
	g_assert_true(ok);

	ok = g_file_get_contents(path, &content, &length, NULL);
	g_assert_true(ok);
	g_assert_cmpint(length, ==, 31 + 257 + 11);
	g_assert_cmpint(memcmp(content, eqf_header, 31), ==, 0);
	g_assert_cmpint(memcmp(content + 31, "Entry1", 6), ==, 0);
	for (i = 6; i < 257; i++)
		g_assert_cmpint((guchar) content[31 + i], ==, 0);
	for (i = 0; i < 11; i++)
		g_assert_cmpint((guchar) content[31 + 257 + i], ==, expect[i]);

	g_free(content);
	g_remove(path);
	g_free(path);
}
static void test_winamp_eqf_read(void)
{
	gchar *path;
	gchar buffer[31 + 257 + 11];
	FILE *file;
	gfloat preamp, bands[EQP_BANDS];
	gboolean ok;
	gint i;

	memset(buffer, 0, sizeof (buffer));
	memcpy(buffer, eqf_header, 31);
	memcpy(buffer + 31, "Read", 4);
	for (i = 0; i < 10; i++)
		buffer[31 + 257 + i] = 32;
	buffer[31 + 257 + 10] = 32;

	path = g_build_filename(test_home, "read.eqf", NULL);
	ok = g_file_set_contents(path, buffer, sizeof (buffer), NULL);
	g_assert_true(ok);

	file = fopen(path, "rb");
	g_assert_nonnull(file);
	ok = eqp_read_winamp_eqf(file, &preamp, bands);
	fclose(file);
	g_assert_true(ok);
	g_assert_cmpfloat_with_epsilon(preamp, -0.19047619f, 1e-6f);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat_with_epsilon(bands[i], -0.19047619f, 1e-6f);

	g_remove(path);
	g_free(path);
}
static void test_auto_load_selection(void)
{
	EqPresetStore *store;
	gchar *dir, *track, *defaultfile, *path;
	gfloat bands[EQP_BANDS], read_preamp, read_bands[EQP_BANDS];
	gboolean ok;

	values(bands);
	dir = g_dir_make_tmp("xmms-eq-auto-XXXXXX", NULL);
	g_assert_nonnull(dir);
	track = g_build_filename(dir, "song.mp3", NULL);

	store = eqp_store_new();

	path = g_strdup_printf("%s.preset", track);
	ok = eqp_write_xmms_preset(path, 1.0f, bands);
	g_assert_true(ok);
	ok = eqp_store_load_auto(store, track, "preset", "default.preset",
				 &read_preamp, read_bands);
	g_assert_true(ok);
	g_assert_cmpfloat(read_preamp, ==, 1.0f);
	g_remove(path);
	g_free(path);

	defaultfile = g_build_filename(dir, "default.preset", NULL);
	ok = eqp_write_xmms_preset(defaultfile, 2.0f, bands);
	g_assert_true(ok);
	ok = eqp_store_load_auto(store, track, "preset", "default.preset",
				 &read_preamp, read_bands);
	g_assert_true(ok);
	g_assert_cmpfloat(read_preamp, ==, 2.0f);
	g_remove(defaultfile);

	eqp_store_save(store, TRUE, "song.mp3", 3.0f, bands);
	g_assert_true(eqp_store_flush(store));
	ok = eqp_store_load_auto(store, track, "preset", "default.preset",
				 &read_preamp, read_bands);
	g_assert_true(ok);
	g_assert_cmpfloat(read_preamp, ==, 3.0f);

	path = g_strdup_printf("%s.", track);
	ok = eqp_write_xmms_preset(path, 9.0f, bands);
	g_assert_true(ok);
	ok = eqp_store_load_auto(store, track, "", "", &read_preamp,
				 read_bands);
	g_assert_true(ok);
	g_assert_cmpfloat(read_preamp, ==, 3.0f);
	g_remove(path);
	g_free(path);

	eqp_store_delete(store, TRUE, "song.mp3");
	eqp_store_save(store, FALSE, "Default", 4.0f, bands);
	g_assert_true(eqp_store_flush(store));
	ok = eqp_store_load_auto(store, track, "preset", "default.preset",
				 &read_preamp, read_bands);
	g_assert_true(ok);
	g_assert_cmpfloat(read_preamp, ==, 4.0f);

	eqp_store_delete(store, FALSE, "Default");
	g_assert_true(eqp_store_flush(store));
	ok = eqp_store_load_auto(store, track, "preset", "default.preset",
				 &read_preamp, read_bands);
	g_assert_false(ok);

	eqp_store_free(store);
	g_free(defaultfile);
	g_free(track);
	g_rmdir(dir);
	g_free(dir);
}

static void cleanup_home(void)
{
	gchar *path;
	static const gchar *const files[] = {
		"eq.preset", "eq.auto_preset",
		"eq.preset.pre-db-v1.bak",
		"eq.auto_preset.pre-db-v1.bak",
		"preset.out", "partial.out", "import.eqf", "export.eqf",
		"read.eqf" };
	gint i;

	for (i = 0; i < (gint) G_N_ELEMENTS(files); i++)
	{
		path = preset_path(files[i]);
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
	gchar *dir;
	int ret;

	dir = g_dir_make_tmp("xmms-eq-presets-XXXXXX", &error);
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

	g_test_add_func("/eq-presets/save-load-roundtrip",
			test_preset_save_load_roundtrip);
	g_test_add_func("/eq-presets/delete", test_preset_delete);
	g_test_add_func("/eq-presets/update-and-append",
			test_preset_update_and_append);
	g_test_add_func("/eq-presets/delete-unknown-keeps-file",
			test_delete_unknown_keeps_file);
	g_test_add_func("/eq-presets/write-xmms-preset-file",
			test_write_xmms_preset_file);
	g_test_add_func("/eq-presets/read-xmms-preset-missing-keys",
			test_read_xmms_preset_missing_keys);
	g_test_add_func("/eq-presets/winamp-eqf-import",
			test_winamp_eqf_import);
	g_test_add_func("/eq-presets/winamp-eqf-export",
			test_winamp_eqf_export);
	g_test_add_func("/eq-presets/winamp-eqf-read", test_winamp_eqf_read);
	g_test_add_func("/eq-presets/auto-load-selection",
			test_auto_load_selection);

	ret = g_test_run();

	cleanup_home();
	return ret;
}
