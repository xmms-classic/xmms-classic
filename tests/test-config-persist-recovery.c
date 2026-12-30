/*
 * Configuration persistence recovery tests with private file adapters.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#include "xmms/config_persist.h"

#include "config-persist-test-support.h"

typedef struct
{
	GMutex lock;
	GCond cond;
	ConfigPersistWriter *writer;
	guint failures;
	guint successes;
}
NotifyLog;

static void notify_log_init(NotifyLog *log, ConfigPersistWriter *writer)
{
	memset(log, 0, sizeof (*log));
	log->writer = writer;
	g_mutex_init(&log->lock);
	g_cond_init(&log->cond);
}

static void notify_log_cb(gpointer data)
{
	NotifyLog *log = data;

	g_mutex_lock(&log->lock);
	if (config_persist_writer_last_ok(log->writer))
		log->successes++;
	else
		log->failures++;
	g_cond_broadcast(&log->cond);
	g_mutex_unlock(&log->lock);
}

static gboolean wait_notify(NotifyLog *log, guint failures, guint successes)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	gboolean ok;

	g_mutex_lock(&log->lock);
	while ((log->failures < failures || log->successes < successes) &&
	       g_get_monotonic_time() < deadline)
		g_cond_wait_until(&log->cond, &log->lock, deadline);
	ok = log->failures >= failures && log->successes >= successes;
	g_mutex_unlock(&log->lock);
	return ok;
}

static void notify_log_clear(NotifyLog *log)
{
	g_cond_clear(&log->cond);
	g_mutex_clear(&log->lock);
}

static void test_backoff_delay(void)
{
	g_assert_cmpuint(config_persist_backoff_delay_ms(250, 4000, 0),
			 ==, 250);
	g_assert_cmpuint(config_persist_backoff_delay_ms(250, 4000, 1),
			 ==, 500);
	g_assert_cmpuint(config_persist_backoff_delay_ms(250, 4000, 4),
			 ==, 4000);
	g_assert_cmpuint(config_persist_backoff_delay_ms(250, 4000, 20),
			 ==, 4000);
	g_assert_cmpuint(config_persist_backoff_delay_ms(250, 4000, 31),
			 ==, 4000);
	g_assert_cmpuint(config_persist_backoff_delay_ms(10, 10, 5), ==, 10);
}

static void test_auto_retry_succeeds(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	FailingAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	NotifyLog log;
	gchar *error;
	gboolean written;

	failing_init(&adapter);
	adapter.fail_point = FAIL_WRITE;
	tracker_init(&tracker);
	written = g_file_set_contents(target, "keep\n", -1, NULL);
	g_assert_true(written);
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_set_retry_policy(writer, 5, 10);
	notify_log_init(&log, writer);
	config_persist_writer_set_notify(writer, notify_log_cb, &log);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "next\n"));
	g_assert_true(wait_notify(&log, 4, 0));
	g_assert_true(config_persist_writer_pending(writer));
	g_assert_false(config_persist_writer_last_ok(writer));
	error = config_persist_writer_dup_error(writer);
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "write:"));
	g_free(error);
	g_assert_cmpstr(read_text(target), ==, "keep\n");
	adapter.fail_point = FAIL_NONE;
	g_assert_true(wait_notify(&log, 4, 1));
	g_assert_false(config_persist_writer_pending(writer));
	g_assert_true(config_persist_writer_last_ok(writer));
	g_assert_null(config_persist_writer_dup_error(writer));
	g_assert_cmpstr(read_text(target), ==, "next\n");
	config_persist_writer_free(writer);
	notify_log_clear(&log);
	tracker_clear(&tracker);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_retry_latest_state(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	FailingAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	NotifyLog log;
	gboolean written;

	failing_init(&adapter);
	adapter.fail_point = FAIL_WRITE;
	tracker_init(&tracker);
	written = g_file_set_contents(target, "old\n", -1, NULL);
	g_assert_true(written);
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_set_retry_policy(writer, 5, 10);
	notify_log_init(&log, writer);
	config_persist_writer_set_notify(writer, notify_log_cb, &log);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "one\n"));
	g_assert_true(wait_notify(&log, 1, 0));
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "two\n"));
	g_assert_true(wait_notify(&log, 2, 0));
	adapter.fail_point = FAIL_NONE;
	g_assert_true(wait_notify(&log, 2, 1));
	g_assert_cmpstr(read_text(target), ==, "two\n");
	g_assert_false(config_persist_writer_pending(writer));
	g_assert_true(config_persist_writer_last_ok(writer));
	g_assert_null(config_persist_writer_dup_error(writer));
	config_persist_writer_free(writer);
	notify_log_clear(&log);
	tracker_clear(&tracker);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_manual_retry(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	FailingAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	NotifyLog log;

	failing_init(&adapter);
	adapter.fail_point = FAIL_WRITE;
	tracker_init(&tracker);
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_set_retry_policy(writer, 60000, 60000);
	notify_log_init(&log, writer);
	config_persist_writer_set_notify(writer, notify_log_cb, &log);
	g_assert_false(config_persist_writer_retry(writer));
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "manual\n"));
	g_assert_false(config_persist_writer_flush(writer));
	g_assert_true(config_persist_writer_pending(writer));
	g_assert_false(config_persist_writer_last_ok(writer));
	adapter.fail_point = FAIL_NONE;
	g_assert_true(config_persist_writer_retry(writer));
	g_assert_true(wait_notify(&log, 1, 1));
	g_assert_cmpstr(read_text(target), ==, "manual\n");
	g_assert_false(config_persist_writer_pending(writer));
	g_assert_true(config_persist_writer_last_ok(writer));
	g_assert_null(config_persist_writer_dup_error(writer));
	g_assert_false(config_persist_writer_retry(writer));
	config_persist_writer_free(writer);
	notify_log_clear(&log);
	tracker_clear(&tracker);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static gboolean wait_writer_idle(ConfigPersistWriter *writer)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (config_persist_writer_pending(writer) &&
	       g_get_monotonic_time() < deadline)
		g_usleep(1000);
	return !config_persist_writer_pending(writer);
}

static gboolean shutdown_timer_fired;

static gboolean shutdown_timer_cb(gpointer data)
{
	(void) data;
	shutdown_timer_fired = TRUE;
	return G_SOURCE_REMOVE;
}

static void test_shutdown_delayed_write_keeps_loop_running(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	WritableAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	gboolean written;

	writable_init(&adapter);
	tracker_init(&tracker);
	written = g_file_set_contents(target, "base\n", -1, NULL);
	g_assert_true(written);
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	writable_arm_delay(&adapter);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "shutdown\n"));
	g_assert_true(writable_wait_entered(&adapter, 1));
	config_persist_writer_shutdown_begin(writer);
	g_assert_true(config_persist_writer_pending(writer));
	shutdown_timer_fired = FALSE;
	g_timeout_add(10, shutdown_timer_cb, NULL);
	while (!shutdown_timer_fired)
		g_main_context_iteration(NULL, TRUE);
	g_assert_true(config_persist_writer_pending(writer));
	g_assert_cmpstr(read_text(target), ==, "base\n");
	writable_release_one(&adapter);
	g_assert_true(wait_writer_idle(writer));
	g_assert_true(config_persist_writer_last_ok(writer));
	g_assert_cmpstr(read_text(target), ==, "shutdown\n");
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	writable_clear(&adapter);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_shutdown_failure_reports_and_retries(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	FailingAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	gchar *error;
	gboolean written;

	failing_init(&adapter);
	adapter.fail_point = FAIL_WRITE;
	tracker_init(&tracker);
	written = g_file_set_contents(target, "keep\n", -1, NULL);
	g_assert_true(written);
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "next\n"));
	config_persist_writer_shutdown_begin(writer);
	g_assert_true(wait_writer_idle(writer));
	g_assert_false(config_persist_writer_last_ok(writer));
	error = config_persist_writer_dup_error(writer);
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "write:"));
	g_free(error);
	g_assert_cmpstr(read_text(target), ==, "keep\n");
	adapter.fail_point = FAIL_NONE;
	g_assert_true(config_persist_writer_retry(writer));
	g_assert_true(wait_writer_idle(writer));
	g_assert_true(config_persist_writer_last_ok(writer));
	g_assert_null(config_persist_writer_dup_error(writer));
	g_assert_cmpstr(read_text(target), ==, "next\n");
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static gboolean post_write_failing;
static guint post_write_failures;

static gboolean failing_post_write(gpointer data, const gchar *filename,
				   gpointer snapshot, gboolean ok,
				   gchar **error)
{
	(void) data;
	(void) filename;
	(void) snapshot;
	if (!ok)
		return TRUE;
	if (post_write_failing)
	{
		post_write_failures++;
		*error = g_strdup("journal-write: simulated failure");
		return FALSE;
	}
	return TRUE;
}

static void test_post_write_failure_latest_pending(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	WritableAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	NotifyLog log;
	gchar *error;
	gboolean written;

	writable_init(&adapter);
	tracker_init(&tracker);
	written = g_file_set_contents(target, "base\n", -1, NULL);
	g_assert_true(written);
	post_write_failing = TRUE;
	post_write_failures = 0;
	writer = make_writer(&adapter.ops, &adapter, &tracker);
	config_persist_writer_set_retry_policy(writer, 60000, 60000);
	config_persist_writer_set_post_write(writer, failing_post_write, NULL);
	notify_log_init(&log, writer);
	config_persist_writer_set_notify(writer, notify_log_cb, &log);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "one\n"));
	g_assert_false(config_persist_writer_flush(writer));
	g_assert_true(config_persist_writer_pending(writer));
	g_assert_false(config_persist_writer_last_ok(writer));
	error = config_persist_writer_dup_error(writer);
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "journal-write"));
	g_free(error);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "two\n"));
	g_assert_false(config_persist_writer_flush(writer));
	g_assert_cmpuint(post_write_failures, ==, 2);
	post_write_failing = FALSE;
	g_assert_true(config_persist_writer_retry(writer));
	g_assert_true(config_persist_writer_flush(writer));
	g_assert_false(config_persist_writer_pending(writer));
	g_assert_true(config_persist_writer_last_ok(writer));
	g_assert_null(config_persist_writer_dup_error(writer));
	g_assert_cmpstr(read_text(target), ==, "two\n");
	config_persist_writer_free(writer);
	notify_log_clear(&log);
	tracker_clear(&tracker);
	writable_clear(&adapter);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/config-persist-recovery/backoff-delay",
			test_backoff_delay);
	g_test_add_func("/config-persist-recovery/auto-retry",
			test_auto_retry_succeeds);
	g_test_add_func("/config-persist-recovery/retry-latest-state",
			test_retry_latest_state);
	g_test_add_func("/config-persist-recovery/manual-retry",
			test_manual_retry);
	g_test_add_func("/config-persist-recovery/post-write-failure-latest",
			test_post_write_failure_latest_pending);
	g_test_add_func("/config-persist-recovery/shutdown-delayed-write",
			test_shutdown_delayed_write_keeps_loop_running);
	g_test_add_func("/config-persist-recovery/shutdown-failure-retry",
			test_shutdown_failure_reports_and_retries);
	return g_test_run();
}
