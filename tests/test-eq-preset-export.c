/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <string.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "../xmms/eq_presets.h"

static void values(gfloat bands[EQP_BANDS])
{
	for (gint i = 0; i < EQP_BANDS; i++)
		bands[i] = 10.0f - i * 2.0f;
}

static const gchar eqf_header[] = "Winamp EQ library file v1.1\x1a!--";

typedef struct
{
	GMainLoop *loop;
	gboolean called;
	gboolean ok;
	gchar *path;
	GThread *callback_thread;
}
ExportWait;

static void export_done(gboolean ok, const gchar * path, gpointer data)
{
	ExportWait *wait = data;

	wait->called = TRUE;
	wait->ok = ok;
	g_free(wait->path);
	wait->path = g_strdup(path);
	wait->callback_thread = g_thread_self();
	if (wait->loop)
		g_main_loop_quit(wait->loop);
}

static void run_async_export(ExportWait * wait, const gchar * path,
			     gfloat preamp, const gfloat bands[EQP_BANDS],
			     gboolean eqf)
{
	wait->loop = g_main_loop_new(NULL, FALSE);
	wait->called = FALSE;
	wait->ok = FALSE;
	g_clear_pointer(&wait->path, g_free);
	wait->callback_thread = NULL;
	if (eqf)
		eqp_write_winamp_eqf_async(path, preamp, bands,
					   export_done, wait);
	else
		eqp_write_xmms_preset_async(path, preamp, bands,
					    export_done, wait);
	g_assert_false(wait->called);
	g_main_loop_run(wait->loop);
	g_assert_true(wait->called);
	{
		GThread *current = g_thread_self();

		g_assert_true(wait->callback_thread == current);
	}
	g_assert_cmpstr(wait->path, ==, path);
	g_main_loop_unref(wait->loop);
	wait->loop = NULL;
}

static void test_async_preset_export(void)
{
	ExportWait wait = { 0 };
	gchar *dir = g_dir_make_tmp("xmms-eq-export-XXXXXX", NULL);
	gchar *path, *content;
	gfloat bands[EQP_BANDS];
	gsize length = 0;
	gboolean ok;

	g_assert_nonnull(dir);
	values(bands);
	path = g_build_filename(dir, "async.out", NULL);
	run_async_export(&wait, path, 1.25f, bands, FALSE);
	g_assert_true(wait.ok);
	ok = g_file_get_contents(path, &content, NULL, NULL);
	g_assert_true(ok);
	g_assert_nonnull(strstr(content, "GainFormat=db-v1"));
	g_assert_nonnull(strstr(content, "Preamp=1.25"));
	g_free(content);
	content = NULL;
	g_remove(path);

	run_async_export(&wait, path, 0.0f, bands, TRUE);
	g_assert_true(wait.ok);
	ok = g_file_get_contents(path, &content, &length, NULL);
	g_assert_true(ok);
	g_assert_cmpuint(length, ==, 31 + 257 + 11);
	g_assert_cmpint(memcmp(content, eqf_header, 31), ==, 0);
	g_free(content);
	g_remove(path);
	g_free(path);

	path = g_build_filename(dir, "missing", "async.out", NULL);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Unable to write equalizer preset*");
	run_async_export(&wait, path, 0.0f, bands, FALSE);
	g_test_assert_expected_messages();
	g_assert_false(wait.ok);
	g_free(path);
	g_free(wait.path);
	g_rmdir(dir);
	g_free(dir);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/eq-preset-export/async", test_async_preset_export);
	return g_test_run();
}
