/*
 * Default playlist persistence tests for the playlist model.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <unistd.h>

#include "xmms.h"
#include "playlist_internal.h"
#include "playlist-model-test.h"
#include "instance_identity.h"

static void remove_tree(const gchar *path)
{
	GDir *dir = g_dir_open(path, 0, NULL);
	const gchar *name;

	if (dir)
	{
		while ((name = g_dir_read_name(dir)) != NULL)
		{
			gchar *child = g_build_filename(path, name, NULL);

			if (g_file_test(child, G_FILE_TEST_IS_DIR) &&
			    !g_file_test(child, G_FILE_TEST_IS_SYMLINK))
				remove_tree(child);
			else
				g_remove(child);
			g_free(child);
		}
		g_dir_close(dir);
	}
	g_rmdir(path);
}

static gchar *begin_persist(void)
{
	gchar *dir;

	playlist_persist_stop();
	reset_state();
	instance_identity_set_session(0);
	dir = g_dir_make_tmp("xmms-playlist-persist-XXXXXX", NULL);
	g_assert_nonnull(dir);
	g_setenv("XMMS_USER_DIR", dir, TRUE);
	playlist_persist_start();
	return dir;
}

static void finish_persist(gchar *dir)
{
	playlist_persist_test_set_hook(NULL);
	playlist_persist_stop();
	reset_state();
	instance_identity_set_session(0);
	remove_tree(dir);
	g_free(dir);
	g_unsetenv("XMMS_USER_DIR");
}

static gchar *read_playlist_file(const gchar *dir, const gchar *name)
{
	gchar *path = g_build_filename(dir, name, NULL);
	gchar *contents = NULL;
	gboolean ok;

	ok = g_file_get_contents(path, &contents, NULL, NULL);
	g_assert_true(ok);
	g_free(path);
	return contents;
}

static gchar *read_default_playlist(const gchar *dir)
{
	return read_playlist_file(dir, "xmms.m3u");
}

static void test_persist_content_changes(void)
{
	gchar *dir = begin_persist();
	gchar *text;

	__playlist_ins_with_info("/tmp/a.mp3", -1, "Title A", 125000);
	__playlist_ins_with_info("/tmp/b.mp3", -1, "Title B", -1);
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/a.mp3\n/tmp/b.mp3\n");
	g_free(text);

	playlist_delete_index(0);
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/b.mp3\n");
	g_free(text);

	__playlist_ins_with_info("/tmp/c.mp3", -1, NULL, -1);
	g_assert_true(playlist_persist_flush());
	playlist_reverse();
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/c.mp3\n/tmp/b.mp3\n");
	g_free(text);

	playlist_clear();
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "");
	g_free(text);
	finish_persist(dir);
}

static void test_persist_metadata_format(void)
{
	gchar *dir = begin_persist();
	gchar *text;

	cfg.use_pl_metadata = FALSE;
	__playlist_ins_with_info("/tmp/a.mp3", -1, "Bravo", 125000);
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/a.mp3\n");
	g_free(text);

	cfg.use_pl_metadata = TRUE;
	playlist_persist_format_changed();
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==,
		"#EXTM3U\n#EXTINF:125,Bravo\n/tmp/a.mp3\n");
	g_free(text);

	cfg.use_pl_metadata = FALSE;
	playlist_persist_format_changed();
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/a.mp3\n");
	g_free(text);
	finish_persist(dir);
}

static void test_persist_failure_keeps_pending(void)
{
	gchar *dir = begin_persist();
	gchar *target = g_build_filename(dir, "xmms.m3u", NULL);
	gchar *text;
	gboolean is_dir;

	g_assert_cmpint(g_mkdir(target, 0700), ==, 0);
	__playlist_ins_with_info("/tmp/a.mp3", -1, NULL, -1);
	g_assert_false(playlist_persist_flush());
	is_dir = g_file_test(target, G_FILE_TEST_IS_DIR);
	g_assert_true(is_dir);

	__playlist_ins_with_info("/tmp/b.mp3", -1, NULL, -1);
	g_assert_false(playlist_persist_flush());
	is_dir = g_file_test(target, G_FILE_TEST_IS_DIR);
	g_assert_true(is_dir);

	g_assert_cmpint(g_rmdir(target), ==, 0);
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/a.mp3\n/tmp/b.mp3\n");
	g_free(text);

	__playlist_ins_with_info("/tmp/c.mp3", -1, NULL, -1);
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/a.mp3\n/tmp/b.mp3\n/tmp/c.mp3\n");
	g_free(text);
	g_free(target);
	finish_persist(dir);
}

typedef struct
{
	GMutex lock;
	GCond cond;
	gboolean hold;
	gboolean entered;
	gboolean release;
	gboolean fail;
	guint calls;
	guint64 first_generation;
}
PersistHook;

static PersistHook persist_hook;

static gboolean persist_hook_cb(guint64 generation)
{
	gboolean proceed = TRUE;

	g_mutex_lock(&persist_hook.lock);
	persist_hook.calls++;
	if (persist_hook.hold && !persist_hook.entered)
	{
		persist_hook.entered = TRUE;
		persist_hook.first_generation = generation;
		g_cond_broadcast(&persist_hook.cond);
		while (!persist_hook.release)
			g_cond_wait(&persist_hook.cond, &persist_hook.lock);
	}
	if (persist_hook.fail)
		proceed = FALSE;
	g_mutex_unlock(&persist_hook.lock);
	return proceed;
}

static void persist_hook_reset(void)
{
	g_mutex_lock(&persist_hook.lock);
	persist_hook.hold = FALSE;
	persist_hook.entered = FALSE;
	persist_hook.release = FALSE;
	persist_hook.fail = FALSE;
	persist_hook.calls = 0;
	persist_hook.first_generation = 0;
	g_mutex_unlock(&persist_hook.lock);
	playlist_persist_test_set_hook(persist_hook_cb);
}

static gboolean persist_hook_wait_entered(void)
{
	gint64 deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;

	g_mutex_lock(&persist_hook.lock);
	while (!persist_hook.entered && g_get_monotonic_time() < deadline)
		g_cond_wait_until(&persist_hook.cond, &persist_hook.lock,
				  deadline);
	gboolean entered = persist_hook.entered;

	g_mutex_unlock(&persist_hook.lock);
	return entered;
}

static void test_persist_coalesces_during_write(void)
{
	gchar *dir = begin_persist();
	gchar *text;
	guint calls;

	persist_hook_reset();
	g_mutex_lock(&persist_hook.lock);
	persist_hook.hold = TRUE;
	g_mutex_unlock(&persist_hook.lock);
	cfg.use_pl_metadata = FALSE;
	playlist_persist_format_changed();
	__playlist_ins_with_info("/tmp/a.mp3", -1, "Alpha", 125000);
	g_assert_true(persist_hook_wait_entered());

	cfg.use_pl_metadata = TRUE;
	playlist_persist_format_changed();
	__playlist_ins_with_info("/tmp/b.mp3", -1, "Bravo", 5000);
	g_mutex_lock(&persist_hook.lock);
	persist_hook.release = TRUE;
	g_cond_broadcast(&persist_hook.cond);
	g_mutex_unlock(&persist_hook.lock);
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==,
		"#EXTM3U\n#EXTINF:125,Alpha\n/tmp/a.mp3\n"
		"#EXTINF:5,Bravo\n/tmp/b.mp3\n");
	g_free(text);
	g_mutex_lock(&persist_hook.lock);
	calls = persist_hook.calls;
	g_assert_cmpuint(persist_hook.first_generation, !=, 0);
	g_mutex_unlock(&persist_hook.lock);
	g_assert_cmpuint(calls, >=, 2);
	finish_persist(dir);
}

static void test_persist_failure_preserves_last_valid(void)
{
	gchar *dir = begin_persist();
	gchar *text;

	__playlist_ins_with_info("/tmp/a.mp3", -1, NULL, -1);
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/a.mp3\n");
	g_free(text);

	persist_hook_reset();
	g_mutex_lock(&persist_hook.lock);
	persist_hook.fail = TRUE;
	g_mutex_unlock(&persist_hook.lock);
	__playlist_ins_with_info("/tmp/b.mp3", -1, NULL, -1);
	g_assert_false(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/a.mp3\n");
	g_free(text);

	g_mutex_lock(&persist_hook.lock);
	persist_hook.fail = FALSE;
	g_mutex_unlock(&persist_hook.lock);
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/a.mp3\n/tmp/b.mp3\n");
	g_free(text);
	finish_persist(dir);
}

static void test_persist_secondary_has_separate_file(void)
{
	gchar *dir = begin_persist();
	gchar *text;
	gchar *path;
	gchar *expected;

	expected = g_build_filename(dir, "xmms.m3u", NULL);
	path = instance_identity_playlist_path();
	g_assert_cmpstr(path, ==, expected);
	g_free(path);
	g_free(expected);
	__playlist_ins_with_info("/tmp/primary.mp3", -1, NULL, -1);
	g_assert_true(playlist_persist_flush());
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/primary.mp3\n");
	g_free(text);

	playlist_persist_stop();
	reset_state();
	instance_identity_set_session(1);
	playlist_persist_start();
	__playlist_ins_with_info("/tmp/secondary.mp3", -1, NULL, -1);
	g_assert_true(playlist_persist_flush());
	text = read_playlist_file(dir, "xmms.1.m3u");
	g_assert_cmpstr(text, ==, "/tmp/secondary.mp3\n");
	g_free(text);
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/primary.mp3\n");
	g_free(text);
	path = g_build_filename(dir, "xmms.1.m3u", NULL);
	expected = instance_identity_playlist_path();
	g_assert_cmpstr(expected, ==, path);
	g_free(expected);
	g_free(path);

	playlist_persist_stop();
	reset_state();
	instance_identity_set_session(0);
	playlist_persist_start();
	path = instance_identity_playlist_path();
	g_assert_true(playlist_load(path));
	g_free(path);
	g_assert_cmpint(get_playlist_length(), ==, 1);
	text = playlist_get_filename(0);
	g_assert_cmpstr(text, ==, "/tmp/primary.mp3");
	g_free(text);
	playlist_clear();
	playlist_persist_stop();
	reset_state();
	instance_identity_set_session(1);
	playlist_persist_start();
	path = instance_identity_playlist_path();
	g_assert_true(playlist_load(path));
	g_free(path);
	g_assert_cmpint(get_playlist_length(), ==, 1);
	text = playlist_get_filename(0);
	g_assert_cmpstr(text, ==, "/tmp/secondary.mp3");
	g_free(text);
	playlist_clear();
	finish_persist(dir);
}

static void test_persist_secondary_failure_leaves_primary(void)
{
	gchar *dir = begin_persist();
	gchar *secondary = g_build_filename(dir, "xmms.1.m3u", NULL);
	gchar *text;

	__playlist_ins_with_info("/tmp/primary.mp3", -1, NULL, -1);
	g_assert_true(playlist_persist_flush());
	playlist_persist_stop();
	reset_state();
	instance_identity_set_session(1);
	g_assert_cmpint(g_mkdir(secondary, 0700), ==, 0);
	playlist_persist_start();
	__playlist_ins_with_info("/tmp/secondary.mp3", -1, NULL, -1);
	g_assert_false(playlist_persist_flush());
	{
		gboolean is_dir = g_file_test(secondary, G_FILE_TEST_IS_DIR);

		g_assert_true(is_dir);
	}
	text = read_default_playlist(dir);
	g_assert_cmpstr(text, ==, "/tmp/primary.mp3\n");
	g_free(text);
	g_assert_cmpint(g_rmdir(secondary), ==, 0);
	g_free(secondary);
	finish_persist(dir);
}

static void test_explicit_save_preserves_last_valid(void)
{
	gchar *dir = g_dir_make_tmp("xmms-playlist-save-XXXXXX", NULL);
	gchar *name;
	gchar *path;
	gchar *text = NULL;
	gboolean ok;
	gint fd;
	ssize_t wrote;
	gint closed;

	playlist_persist_stop();
	reset_state();
	g_assert_nonnull(dir);
	name = g_strnfill(250, 'a');
	path = g_build_filename(dir, name, NULL);
	fd = g_open(path, O_CREAT | O_TRUNC | O_WRONLY, 0600);
	g_assert_cmpint(fd, >=, 0);
	wrote = write(fd, "keep\n", 5);
	g_assert_cmpint(wrote, ==, 5);
	closed = close(fd);
	g_assert_cmpint(closed, ==, 0);
	__playlist_ins_with_info("/tmp/a.mp3", -1, NULL, -1);

	errno = 0;
	g_assert_false(playlist_save(path, FALSE));
	g_assert_cmpint(errno, !=, 0);
	ok = g_file_get_contents(path, &text, NULL, NULL);
	g_assert_true(ok);
	g_assert_cmpstr(text, ==, "keep\n");

	g_free(text);
	g_free(path);
	g_free(name);
	remove_tree(dir);
	g_free(dir);
	reset_state();
}

void playlist_model_persist_register_tests(void)
{
	g_test_add_func("/playlist-model/persist-content-changes",
			test_persist_content_changes);
	g_test_add_func("/playlist-model/persist-metadata-format",
			test_persist_metadata_format);
	g_test_add_func("/playlist-model/persist-coalesces-during-write",
			test_persist_coalesces_during_write);
	g_test_add_func("/playlist-model/persist-failure-keeps-pending",
			test_persist_failure_keeps_pending);
	g_test_add_func("/playlist-model/persist-failure-keeps-valid",
			test_persist_failure_preserves_last_valid);
	g_test_add_func("/playlist-model/save-preserves-last-valid",
			test_explicit_save_preserves_last_valid);
	g_test_add_func("/playlist-model/persist-secondary-separate",
			test_persist_secondary_has_separate_file);
	g_test_add_func("/playlist-model/persist-secondary-failure",
			test_persist_secondary_failure_leaves_primary);
}
