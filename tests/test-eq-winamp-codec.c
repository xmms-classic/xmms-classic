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
#include "../xmms/eq_presets_internal.h"

static const gchar eqf_header[] = "Winamp EQ library file v1.1\x1a!--";
static gchar *test_home;

static gchar *temp_path(const gchar * name)
{
	return g_build_filename(test_home, name, NULL);
}

static gboolean write_file(const gchar * name, const guint8 * data,
			   gsize length)
{
	gchar *path = temp_path(name);
	gboolean ok = g_file_set_contents(path, (const gchar *) data, length,
					 NULL);

	g_free(path);
	return ok;
}

static FILE *open_file(const gchar * name, const gchar * mode)
{
	gchar *path = temp_path(name);
	FILE *file = fopen(path, mode);

	g_free(path);
	return file;
}

static void append_record(GByteArray * buffer, const gchar * name,
			  const guchar bands[EQP_BANDS], guchar preamp)
{
	gsize i;

	g_byte_array_append(buffer, (const guint8 *) name, strlen(name) + 1);
	for (i = strlen(name) + 1; i < 257; i++)
		g_byte_array_append(buffer, (const guint8 *) "", 1);
	g_byte_array_append(buffer, bands, EQP_BANDS);
	g_byte_array_append(buffer, &preamp, 1);
}

static void init_buffer(GByteArray * buffer)
{
	g_byte_array_append(buffer, (const guint8 *) eqf_header, 31);
}

static void test_all_byte_values_roundtrip(void)
{
	gint value;

	for (value = 0; value < 64; value++)
	{
		gfloat db = eqp_eqf_decode_byte((guchar) value);
		guchar encoded = 0;

		g_assert_true(eqp_eqf_encode_db(db, &encoded));
		g_assert_cmpint(encoded, ==, value);
	}
	g_assert_cmpfloat(eqp_eqf_decode_byte(31), ==, 0.0f);
	g_assert_cmpfloat_with_epsilon(eqp_eqf_decode_byte(32),
				       -0.19047619f, 1e-6f);
	g_assert_cmpfloat_with_epsilon(eqp_eqf_decode_byte(0), 12.0f, 1e-6f);
	g_assert_cmpfloat_with_epsilon(eqp_eqf_decode_byte(63), -12.0f,
				       1e-6f);
}

static void test_public_all_byte_values(void)
{
	GByteArray *buffer = g_byte_array_new();
	FILE *file;
	GList *list;
	GList *node;
	gint value;
	gint i;

	init_buffer(buffer);
	for (value = 0; value < 64; value++)
	{
		guchar bands[EQP_BANDS];
		gchar name[16];

		for (i = 0; i < EQP_BANDS; i++)
			bands[i] = 31;
		bands[0] = (guchar) value;
		g_snprintf(name, sizeof (name), "b%d", value);
		append_record(buffer, name, bands, (guchar) value);
	}
	g_assert_true(write_file("all.eqf", buffer->data, buffer->len));
	g_byte_array_free(buffer, TRUE);

	file = open_file("all.eqf", "rb");
	g_assert_nonnull(file);
	list = eqp_import_winamp_eqf(file);
	fclose(file);
	g_assert_cmpint(g_list_length(list), ==, 64);
	for (node = list, value = 0; node; node = g_list_next(node), value++)
	{
		EqPreset *preset = node->data;

		g_assert_cmpfloat(preset->preamp, ==,
				  eqp_eqf_decode_byte((guchar) value));
		g_assert_cmpfloat(preset->bands[0], ==,
				  eqp_eqf_decode_byte((guchar) value));
		for (i = 1; i < EQP_BANDS; i++)
			g_assert_cmpfloat(preset->bands[i], ==, 0.0f);
	}
	eqp_free_presets(list);
}

static void test_export_encodes_every_byte(void)
{
	gint value;

	for (value = 0; value < 64; value++)
	{
		gfloat bands[EQP_BANDS];
		guchar found[11];
		gchar *path;
		gsize length = 0;
		gchar *contents = NULL;
		gboolean ok;
		gfloat preamp = eqp_eqf_decode_byte((guchar) value);
		gint i;

		for (i = 0; i < EQP_BANDS; i++)
			bands[i] = eqp_eqf_decode_byte((guchar) value);
		path = temp_path("export.eqf");
		g_assert_true(eqp_write_winamp_eqf(path, preamp, bands));
		ok = g_file_get_contents(path, &contents, &length, NULL);
		g_assert_true(ok);
		g_assert_cmpint(length, ==, 31 + 257 + 11);
		memcpy(found, contents + 31 + 257, sizeof (found));
		for (i = 0; i < 11; i++)
			g_assert_cmpint(found[i], ==, value);
		g_free(contents);
		g_remove(path);
		g_free(path);
	}
}

static void test_valid_single_and_bulk_records(void)
{
	GByteArray *buffer = g_byte_array_new();
	guchar a[EQP_BANDS] = { 31, 32, 30, 31, 31, 31, 31, 31, 31, 31 };
	guchar b[EQP_BANDS] = { 0, 63, 31, 31, 31, 31, 31, 31, 31, 31 };
	FILE *file;
	GList *list;
	gfloat preamp = 99.0f;
	gfloat bands[EQP_BANDS];
	gint i;

	init_buffer(buffer);
	append_record(buffer, "First", a, 32);
	append_record(buffer, "Second", b, 0);
	g_assert_true(write_file("bulk.eqf", buffer->data, buffer->len));
	g_byte_array_free(buffer, TRUE);

	for (i = 0; i < EQP_BANDS; i++)
		bands[i] = 99.0f;
	file = open_file("bulk.eqf", "rb");
	g_assert_nonnull(file);
	g_assert_true(eqp_read_winamp_eqf(file, &preamp, bands));
	fclose(file);
	g_assert_cmpfloat_with_epsilon(preamp, eqp_eqf_decode_byte(32),
				       1e-6f);
	for (i = 0; i < EQP_BANDS; i++)
		g_assert_cmpfloat_with_epsilon(bands[i],
					       eqp_eqf_decode_byte(a[i]),
					       1e-6f);

	file = open_file("bulk.eqf", "rb");
	g_assert_nonnull(file);
	list = eqp_import_winamp_eqf(file);
	fclose(file);
	g_assert_cmpint(g_list_length(list), ==, 2);
	g_assert_cmpstr(((EqPreset *) list->data)->name, ==, "First");
	g_assert_cmpstr(((EqPreset *) list->next->data)->name, ==,
			"Second");
	eqp_free_presets(list);
}

static void expect_read_rejected(const gchar * name)
{
	gfloat preamp = 7.5f;
	gfloat bands[EQP_BANDS];
	FILE *file;
	GList *list;
	gint i;

	for (i = 0; i < EQP_BANDS; i++)
		bands[i] = 6.5f;
	file = open_file(name, "rb");
	g_assert_nonnull(file);
	g_assert_false(eqp_read_winamp_eqf(file, &preamp, bands));
	fclose(file);
	g_assert_cmpfloat(preamp, ==, 7.5f);
	for (i = 0; i < EQP_BANDS; i++)
		g_assert_cmpfloat(bands[i], ==, 6.5f);
	file = open_file(name, "rb");
	g_assert_nonnull(file);
	list = eqp_import_winamp_eqf(file);
	fclose(file);
	g_assert_null(list);
}

static void test_invalid_files_rejected(void)
{
	GByteArray *buffer;
	guchar good[EQP_BANDS];
	guchar bad[EQP_BANDS];
	gint i;

	for (i = 0; i < EQP_BANDS; i++)
		good[i] = 31;
	memcpy(bad, good, sizeof (bad));
	bad[5] = 64;

	buffer = g_byte_array_new();
	g_byte_array_append(buffer, (const guint8 *) "BAD HEADER", 10);
	g_assert_true(write_file("bad-header.eqf", buffer->data,
				 buffer->len));
	expect_read_rejected("bad-header.eqf");
	g_byte_array_set_size(buffer, 0);
	init_buffer(buffer);
	g_byte_array_set_size(buffer, 20);
	g_assert_true(write_file("short-header.eqf", buffer->data,
				 buffer->len));
	expect_read_rejected("short-header.eqf");
	g_byte_array_set_size(buffer, 0);
	init_buffer(buffer);
	g_assert_true(write_file("empty.eqf", buffer->data, buffer->len));
	expect_read_rejected("empty.eqf");

	g_byte_array_set_size(buffer, 0);
	init_buffer(buffer);
	append_record(buffer, "Bad", good, 31);
	buffer->data[31 + 257 + 4] = 64;
	g_assert_true(write_file("bad-byte.eqf", buffer->data,
				 buffer->len));
	expect_read_rejected("bad-byte.eqf");

	g_byte_array_set_size(buffer, 0);
	init_buffer(buffer);
	append_record(buffer, "Bad", good, 64);
	g_assert_true(write_file("bad-preamp.eqf", buffer->data,
				 buffer->len));
	expect_read_rejected("bad-preamp.eqf");

	g_byte_array_set_size(buffer, 0);
	init_buffer(buffer);
	append_record(buffer, "First", good, 31);
	append_record(buffer, "Second", bad, 31);
	g_assert_true(write_file("bad-later.eqf", buffer->data,
				 buffer->len));
	expect_read_rejected("bad-later.eqf");

	g_byte_array_set_size(buffer, 0);
	init_buffer(buffer);
	append_record(buffer, "First", good, 31);
	append_record(buffer, "Second", good, 31);
	buffer->data[buffer->len - 1] = 64;
	g_assert_true(write_file("bad-last-preamp.eqf", buffer->data,
				 buffer->len));
	expect_read_rejected("bad-last-preamp.eqf");

	g_byte_array_set_size(buffer, 0);
	init_buffer(buffer);
	append_record(buffer, "First", good, 31);
	g_byte_array_append(buffer, (const guint8 *) "Truncated", 9);
	g_assert_true(write_file("truncated.eqf", buffer->data,
				 buffer->len));
	expect_read_rejected("truncated.eqf");

	g_byte_array_set_size(buffer, 0);
	init_buffer(buffer);
	{
		gsize j;

		for (j = 0; j < 257; j++)
			g_byte_array_append(buffer, (const guint8 *) "x",
					    1);
	}
	g_byte_array_append(buffer, good, sizeof (good));
	g_byte_array_append(buffer, (const guint8 *) "", 1);
	g_assert_true(write_file("unterminated.eqf", buffer->data,
				 buffer->len));
	expect_read_rejected("unterminated.eqf");
	g_byte_array_free(buffer, TRUE);
}

static void test_store_import_is_atomic(void)
{
	EqPresetStore *store;
	const GList *list;
	GByteArray *buffer = g_byte_array_new();
	guchar good[EQP_BANDS];
	guchar bad[EQP_BANDS];
	gfloat bands[EQP_BANDS];
	gchar *path, *before, *after;
	gboolean ok;
	gint i;

	for (i = 0; i < EQP_BANDS; i++)
	{
		good[i] = 31;
		bands[i] = 0.0f;
	}
	memcpy(bad, good, sizeof (bad));
	bad[2] = 64;

	store = eqp_store_new();
	eqp_store_save(store, FALSE, "Keep", 1.5f, bands);
	g_assert_true(eqp_store_flush(store));
	path = g_build_filename(test_home, ".xmms", "eq.preset", NULL);
	ok = g_file_get_contents(path, &before, NULL, NULL);
	g_assert_true(ok);

	init_buffer(buffer);
	append_record(buffer, "First", good, 31);
	append_record(buffer, "Broken", bad, 31);
	g_assert_true(write_file("broken-store.eqf", buffer->data,
				 buffer->len));

	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Ignoring invalid Winamp equalizer preset file*");
	{
		FILE *file = open_file("broken-store.eqf", "rb");

		g_assert_nonnull(file);
		eqp_store_import_winamp(store, file);
		fclose(file);
	}
	g_test_assert_expected_messages();
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 1);
	g_assert_cmpstr(((EqPreset *) list->data)->name, ==, "Keep");
	g_assert_true(eqp_store_flush(store));
	ok = g_file_get_contents(path, &after, NULL, NULL);
	g_assert_true(ok);
	g_assert_cmpstr(after, ==, before);
	g_free(before);
	g_free(after);

	g_byte_array_set_size(buffer, 0);
	init_buffer(buffer);
	append_record(buffer, "One", good, 32);
	append_record(buffer, "Two", good, 0);
	g_assert_true(write_file("valid-store.eqf", buffer->data,
				 buffer->len));
	g_byte_array_free(buffer, TRUE);
	{
		FILE *file = open_file("valid-store.eqf", "rb");

		g_assert_nonnull(file);
		eqp_store_import_winamp(store, file);
		fclose(file);
	}
	g_assert_true(eqp_store_flush(store));
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==, 3);
	g_assert_cmpstr(((EqPreset *) list->data)->name, ==, "Keep");
	g_assert_cmpstr(((EqPreset *) list->next->data)->name, ==, "One");
	g_assert_cmpstr(((EqPreset *) list->next->next->data)->name, ==,
			"Two");
	g_free(path);
	eqp_store_free(store);
}

static void cleanup_home(void)
{
	static const gchar *const files[] = {
		"eq.preset", "eq.auto_preset", "eq.preset.pre-db-v1.bak",
		"all.eqf", "export.eqf", "bulk.eqf", "bad-header.eqf",
		"short-header.eqf", "empty.eqf", "bad-byte.eqf",
		"bad-preamp.eqf", "bad-later.eqf", "bad-last-preamp.eqf",
		"truncated.eqf", "unterminated.eqf", "broken-store.eqf",
		"valid-store.eqf"
	};
	gchar *path;
	gint i;

	for (i = 0; i < (gint) G_N_ELEMENTS(files); i++)
	{
		path = temp_path(files[i]);
		g_remove(path);
		g_free(path);
	}
	path = g_build_filename(test_home, ".xmms", "eq.preset", NULL);
	g_remove(path);
	g_free(path);
	path = g_build_filename(test_home, ".xmms", NULL);
	g_rmdir(path);
	g_free(path);
	g_rmdir(test_home);
	g_free(test_home);
}

int main(int argc, char **argv)
{
	GError *error = NULL;
	gchar *dir, *xmms_dir;
	int ret;

	dir = g_dir_make_tmp("xmms-eq-winamp-codec-XXXXXX", &error);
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
	g_test_add_func("/eq-winamp-codec/all-byte-values",
			test_all_byte_values_roundtrip);
	g_test_add_func("/eq-winamp-codec/public-all-byte-values",
			test_public_all_byte_values);
	g_test_add_func("/eq-winamp-codec/export-encodes-every-byte",
			test_export_encodes_every_byte);
	g_test_add_func("/eq-winamp-codec/valid-single-and-bulk",
			test_valid_single_and_bulk_records);
	g_test_add_func("/eq-winamp-codec/invalid-files-rejected",
			test_invalid_files_rejected);
	g_test_add_func("/eq-winamp-codec/store-import-atomic",
			test_store_import_is_atomic);

	ret = g_test_run();
	cleanup_home();
	return ret;
}
