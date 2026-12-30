/*
 * Configuration persistence tests with private file adapters.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <errno.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "xmms/config_persist.h"
#include "xmms/config_eq.h"
#include "xmms/eq_gain.h"
#include "xmms/eq_store_format.h"

#include "config-persist-test-support.h"


static void test_atomic_permissions(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	WritableAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	struct stat st;
	guint i;

	writable_init(&adapter);
	tracker_init(&tracker);
	{
		gboolean written = g_file_set_contents(target, "old\n", -1, NULL);

		g_assert_true(written);
	}
	g_assert_cmpint(g_chmod(target, 0640), ==, 0);
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "new\n"));
	g_assert_true(config_persist_writer_flush(writer));
	g_assert_false(config_persist_writer_pending(writer));
	g_assert_false(config_persist_writer_writing(writer));
	g_assert_true(config_persist_writer_last_ok(writer));
	g_assert_null(config_persist_writer_dup_error(writer));
	g_assert_cmpstr(read_text(target), ==, "new\n");
	g_assert_cmpint(stat(target, &st), ==, 0);
	g_assert_cmpuint(st.st_mode & 07777, ==, 0640);
	g_assert_cmpuint(adapter.rename_calls, ==, 1);
	g_assert_cmpuint(adapter.fsync_parent_calls, ==, 1);
	for (i = 0; i < adapter.temp_paths->len; i++)
	{
		const gchar *temp = g_ptr_array_index(adapter.temp_paths, i);
		gchar *temp_dir = g_path_get_dirname(temp);

		g_assert_cmpstr(temp_dir, ==, dir);
		g_free(temp_dir);
	}
	assert_clean_dir(dir, "config", adapter.temp_paths);
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	writable_clear(&adapter);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_partial_writes(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	WritableAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;

	writable_init(&adapter);
	adapter.max_chunk = 3;
	tracker_init(&tracker);
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "abcdefghij\n"));
	g_assert_true(config_persist_writer_flush(writer));
	g_assert_cmpstr(read_text(target), ==, "abcdefghij\n");
	g_assert_cmpuint(adapter.write_calls, >, 1);
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	writable_clear(&adapter);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_off_thread_serialize(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	WritableAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	GThread *owner = g_thread_self();

	writable_init(&adapter);
	tracker_init(&tracker);
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "value\n"));
	g_assert_true(config_persist_writer_flush(writer));
	g_assert_nonnull(tracker.thread);
	g_assert_true(tracker.thread != owner);
	g_assert_cmpuint(tracker.free_count, ==, 1);
	g_assert_cmpuint(tracker.contents->len, ==, 1);
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	writable_clear(&adapter);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_ordered_delayed_write(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	WritableAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;

	writable_init(&adapter);
	tracker_init(&tracker);
	{
		gboolean written = g_file_set_contents(target, "base\n", -1, NULL);

		g_assert_true(written);
	}
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	writable_arm_delay(&adapter);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "alpha\n"));
	g_assert_true(writable_wait_entered(&adapter, 1));
	g_assert_cmpstr(read_text(target), ==, "base\n");
	g_assert_true(config_persist_writer_pending(writer));
	g_assert_true(config_persist_writer_writing(writer));
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "bravo\n"));
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "charlie\n"));
	g_assert_true(config_persist_writer_pending(writer));
	writable_arm_delay(&adapter);
	writable_release_one(&adapter);
	g_assert_true(writable_wait_entered(&adapter, 2));
	g_assert_cmpstr(read_text(target), ==, "alpha\n");
	g_assert_true(config_persist_writer_pending(writer));
	writable_release_one(&adapter);
	g_assert_true(config_persist_writer_flush(writer));
	g_assert_cmpstr(read_text(target), ==, "charlie\n");
	g_assert_false(config_persist_writer_pending(writer));
	g_assert_true(config_persist_writer_last_ok(writer));
	g_assert_cmpuint(tracker.contents->len, ==, 2);
	g_assert_cmpstr(g_ptr_array_index(tracker.contents, 0), ==, "alpha\n");
	g_assert_cmpstr(g_ptr_array_index(tracker.contents, 1), ==, "charlie\n");
	g_assert_cmpuint(tracker.free_count, ==, 3);
	assert_clean_dir(dir, "config", adapter.temp_paths);
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	writable_clear(&adapter);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void run_failure_case(FailPoint point, const gchar *op_name,
			     const gchar *expected_after_failure)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	FailingAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	gchar *error;

	failing_init(&adapter);
	adapter.fail_point = point;
	tracker_init(&tracker);
	{
		gboolean written = g_file_set_contents(target, "keep\n", -1, NULL);

		g_assert_true(written);
	}
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "next\n"));
	g_assert_false(config_persist_writer_flush(writer));
	g_assert_false(config_persist_writer_last_ok(writer));
	g_assert_false(config_persist_writer_writing(writer));
	g_assert_true(config_persist_writer_pending(writer));
	error = config_persist_writer_dup_error(writer);
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, op_name));
	g_free(error);
	g_assert_cmpstr(read_text(target), ==, expected_after_failure);
	assert_clean_dir(dir, "config", NULL);
	adapter.fail_point = FAIL_NONE;
	g_assert_true(config_persist_writer_flush(writer));
	g_assert_cmpstr(read_text(target), ==, "next\n");
	g_assert_false(config_persist_writer_pending(writer));
	g_assert_true(config_persist_writer_last_ok(writer));
	g_assert_null(config_persist_writer_dup_error(writer));
	assert_clean_dir(dir, "config", NULL);
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_fail_write(void)
{
	run_failure_case(FAIL_WRITE, "write:", "keep\n");
}

static void test_fail_fsync(void)
{
	run_failure_case(FAIL_FSYNC, "fsync:", "keep\n");
}

static void test_fail_close(void)
{
	run_failure_case(FAIL_CLOSE, "close:", "keep\n");
}

static void test_fail_rename(void)
{
	run_failure_case(FAIL_RENAME, "rename:", "keep\n");
}

static void test_fail_permission(void)
{
	run_failure_case(FAIL_CHMOD, "chmod:", "keep\n");
}

static void test_fail_parent_sync(void)
{
	run_failure_case(FAIL_FSYNC_PARENT, "fsync-parent:", "next\n");
}

static void test_fail_temp(void)
{
	run_failure_case(FAIL_TEMP, "temp:", "keep\n");
}

static void test_fail_stat(void)
{
	run_failure_case(FAIL_STAT, "stat:", "keep\n");
}

static gboolean fail_serialize;

static gchar *serialize_or_fail(gpointer data, gsize *length)
{
	if (fail_serialize)
		return NULL;
	return test_serialize(data, length);
}

static void test_serialize_failure(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	WritableAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	gchar *error;

	writable_init(&adapter);
	tracker_init(&tracker);
	gboolean keep_written = g_file_set_contents(target, "keep\n", -1, NULL);

	g_assert_true(keep_written);
	writer = config_persist_writer_new(&adapter.ops, &adapter,
					   serialize_or_fail, test_free_snapshot);
	fail_serialize = TRUE;
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "next\n"));
	g_assert_false(config_persist_writer_flush(writer));
	g_assert_false(config_persist_writer_last_ok(writer));
	g_assert_true(config_persist_writer_pending(writer));
	error = config_persist_writer_dup_error(writer);
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "serialize:"));
	g_free(error);
	g_assert_cmpstr(read_text(target), ==, "keep\n");
	fail_serialize = FALSE;
	g_assert_true(config_persist_writer_flush(writer));
	g_assert_cmpstr(read_text(target), ==, "next\n");
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	writable_clear(&adapter);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_symlink_target_preserved(void)
{
	gchar *dir = make_dir();
	gchar *real = g_build_filename(dir, "real-config", NULL);
	gchar *link = g_build_filename(dir, "link-config", NULL);
	gchar *entry = g_build_filename(dir, "config", NULL);
	WritableAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	gboolean real_written;
	gint linked;

	writable_init(&adapter);
	tracker_init(&tracker);
	real_written = g_file_set_contents(real, "old\n", -1, NULL);
	g_assert_true(real_written);
	linked = symlink("real-config", link);
	g_assert_cmpint(linked, ==, 0);
	linked = symlink("link-config", entry);
	g_assert_cmpint(linked, ==, 0);
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_submit(writer, entry,
				     snapshot_new(&tracker, "new\n"));
	g_assert_true(config_persist_writer_flush(writer));
	{
		gboolean entry_is_link = g_file_test(entry,
						     G_FILE_TEST_IS_SYMLINK);
		gboolean link_is_link = g_file_test(link,
						    G_FILE_TEST_IS_SYMLINK);

		g_assert_true(entry_is_link);
		g_assert_true(link_is_link);
	}
	g_assert_cmpstr(read_text(real), ==, "new\n");
	g_assert_cmpstr(read_text(entry), ==, "new\n");
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	writable_clear(&adapter);
	g_remove(entry);
	g_remove(link);
	g_remove(real);
	remove_tree(dir);
	g_free(real);
	g_free(link);
	g_free(entry);
	g_free(dir);
}


static gboolean cfg_marker(ConfigFile *file, const gchar *expected)
{
	gchar *value = NULL;
	gboolean ok = xmms_cfg_read_string(file, "xmms",
					   EQ_GAIN_FORMAT_CONFIG_KEY, &value);
	gboolean match = ok && g_strcmp0(value, expected) == 0;

	g_free(value);
	return match;
}

static void test_config_eq_migration_backup_conflict(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	gchar *backup = g_strconcat(target, EQ_STORE_BACKUP_SUFFIX, NULL);
	gchar *original = g_strdup("[xmms]\n"
				   "equalizer_preamp=10\n"
				   "snap_distance=17\n"
				   "[unrelated]\nkeep=42\n");
	gfloat db = 0.0f, bands[CONFIG_EQ_BANDS] = { 0 };
	ConfigFile *file;
	ConfigEqSnapshot snap;
	gchar *text, *error = NULL;
	gboolean ok;

	ok = g_file_set_contents(target, original, -1, NULL);
	g_assert_true(ok);
	g_assert_true(eq_gain_legacy_to_db(10.0, &db));
	config_eq_state_reset();
	config_eq_note_loaded(EQ_GAIN_FORMAT_ABSENT, db, bands);
	file = xmms_cfg_open_file(target);
	g_assert_nonnull(file);
	xmms_cfg_write_int(file, "other", "added", 5);
	config_eq_snapshot_migration(&snap, db, bands);
	g_assert_true(config_eq_snapshot_apply(&snap, target, TRUE, file));
	{
		gboolean is_regular = g_file_test(backup, G_FILE_TEST_IS_REGULAR);

		g_assert_true(is_regular);
	}
	text = read_text(backup);
	g_assert_cmpstr(text, ==, original);
	g_free(text);
	g_assert_true(cfg_marker(file, EQ_GAIN_FORMAT_DB_V1_VALUE));
	config_eq_snapshot_complete(&snap, TRUE);
	config_eq_snapshot_clear(&snap);
	ok = eq_store_write_config_atomic(file, target, &error);
	g_assert_true(ok);
	g_free(error);
	xmms_cfg_free(file);

	file = xmms_cfg_open_file(target);
	g_assert_nonnull(file);
	eq_store_write_gain(file, "xmms", "equalizer_preamp", 5.5f);
	config_eq_state_reset();
	config_eq_note_loaded(EQ_GAIN_FORMAT_ABSENT, db, bands);
	config_eq_snapshot_migration(&snap, db, bands);
	g_assert_true(config_eq_snapshot_apply(&snap, target, TRUE, file));
	config_eq_snapshot_clear(&snap);
	{
		gfloat value = 0.0f;

		g_assert_true(xmms_cfg_read_float(file, "xmms",
						  "equalizer_preamp", &value));
		g_assert_cmpfloat(value, ==, 5.5f);
	}
	xmms_cfg_free(file);
	text = read_text(backup);
	g_assert_cmpstr(text, ==, original);
	g_free(text);
	g_free(original);
	g_free(backup);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}


void register_config_persist_order_tests(void);

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/config-persist/atomic-permissions",
			test_atomic_permissions);
	g_test_add_func("/config-persist/partial-writes",
			test_partial_writes);
	g_test_add_func("/config-persist/off-thread-serialize",
			test_off_thread_serialize);
	g_test_add_func("/config-persist/ordered-delayed-write",
			test_ordered_delayed_write);
	g_test_add_func("/config-persist/fail-write", test_fail_write);
	g_test_add_func("/config-persist/fail-fsync", test_fail_fsync);
	g_test_add_func("/config-persist/fail-close", test_fail_close);
	g_test_add_func("/config-persist/fail-rename", test_fail_rename);
	g_test_add_func("/config-persist/fail-permission",
			test_fail_permission);
	g_test_add_func("/config-persist/fail-parent-sync",
			test_fail_parent_sync);
	g_test_add_func("/config-persist/fail-temp", test_fail_temp);
	g_test_add_func("/config-persist/fail-stat", test_fail_stat);
	g_test_add_func("/config-persist/serialize-failure",
			test_serialize_failure);
	g_test_add_func("/config-persist/symlink-target",
			test_symlink_target_preserved);
	g_test_add_func("/config-persist/eq-config-migration-backup",
			test_config_eq_migration_backup_conflict);
	register_config_persist_order_tests();
	return g_test_run();
}
