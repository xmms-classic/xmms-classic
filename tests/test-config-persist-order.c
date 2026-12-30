/*
 * Snapshot ordering tests for the configuration persistence worker.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <errno.h>
#include <string.h>

#include "config-persist-test-support.h"

typedef struct
{
	ConfigPersistFileOps ops;
	gint fail_writes;
}
OnceAdapter;

typedef struct
{
	gchar *text;
	guint order;
	SerializeTracker *tracker;
}
OrderSnapshot;

static gssize once_write_fd(gpointer data, gint fd, const gchar *buffer,
			    gsize length)
{
	OnceAdapter *adapter = data;

	if (adapter->fail_writes > 0)
	{
		adapter->fail_writes--;
		errno = EIO;
		return -1;
	}
	return base_ops()->write_fd(NULL, fd, buffer, length);
}

static void once_init(OnceAdapter *adapter, gint fail_writes)
{
	memset(adapter, 0, sizeof (*adapter));
	adapter->ops = *base_ops();
	adapter->ops.write_fd = once_write_fd;
	adapter->fail_writes = fail_writes;
}

static gchar *order_serialize(gpointer data, gsize *length)
{
	OrderSnapshot *snapshot = data;
	SerializeTracker *tracker = snapshot->tracker;
	gchar *record = g_strdup_printf("%u:%s", snapshot->order,
					snapshot->text);

	g_mutex_lock(&tracker->lock);
	g_ptr_array_add(tracker->contents, record);
	tracker->thread = g_thread_self();
	g_mutex_unlock(&tracker->lock);
	if (length)
		*length = strlen(snapshot->text);
	return g_strdup(snapshot->text);
}

static void order_free(gpointer data)
{
	OrderSnapshot *snapshot = data;

	g_mutex_lock(&snapshot->tracker->lock);
	snapshot->tracker->free_count++;
	g_mutex_unlock(&snapshot->tracker->lock);
	g_free(snapshot->text);
	g_free(snapshot);
}

static gpointer order_snapshot_new(SerializeTracker *tracker, guint order,
				   const gchar *text)
{
	OrderSnapshot *snapshot = g_new0(OrderSnapshot, 1);

	snapshot->text = g_strdup(text);
	snapshot->order = order;
	snapshot->tracker = tracker;
	return snapshot;
}

static void test_retry_preserves_snapshot_order(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	OnceAdapter adapter;
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	gboolean written;

	once_init(&adapter, 1);
	tracker_init(&tracker);
	written = g_file_set_contents(target, "base\n", -1, NULL);
	g_assert_true(written);
	writer = config_persist_writer_new(&adapter.ops, &adapter,
					   order_serialize, order_free);
	config_persist_writer_submit(writer, target,
				     order_snapshot_new(&tracker, 1,
							"value-a\n"));
	g_assert_false(config_persist_writer_flush(writer));
	g_assert_cmpstr(read_text(target), ==, "base\n");
	g_assert_true(config_persist_writer_pending(writer));
	g_assert_cmpuint(tracker.contents->len, ==, 1);
	g_assert_cmpuint(tracker.free_count, ==, 0);
	g_assert_cmpstr(g_ptr_array_index(tracker.contents, 0), ==,
			"1:value-a\n");
	g_assert_true(config_persist_writer_flush(writer));
	g_assert_cmpstr(read_text(target), ==, "value-a\n");
	g_assert_cmpuint(tracker.contents->len, ==, 2);
	g_assert_cmpstr(g_ptr_array_index(tracker.contents, 1), ==,
			"1:value-a\n");
	g_assert_cmpuint(tracker.free_count, ==, 1);
	g_assert_false(config_persist_writer_pending(writer));
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_coalesced_snapshot_keeps_newest_order(void)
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
	writer = config_persist_writer_new(&adapter.ops, &adapter,
					   order_serialize, order_free);
	writable_arm_delay(&adapter);
	config_persist_writer_submit(writer, target,
				     order_snapshot_new(&tracker, 1, "one\n"));
	g_assert_true(writable_wait_entered(&adapter, 1));
	config_persist_writer_submit(writer, target,
				     order_snapshot_new(&tracker, 2, "two\n"));
	config_persist_writer_submit(writer, target,
				     order_snapshot_new(&tracker, 3, "three\n"));
	writable_arm_delay(&adapter);
	writable_release_one(&adapter);
	g_assert_true(writable_wait_entered(&adapter, 2));
	writable_release_one(&adapter);
	g_assert_true(config_persist_writer_flush(writer));
	g_assert_cmpstr(read_text(target), ==, "three\n");
	g_assert_cmpuint(tracker.contents->len, ==, 2);
	g_assert_cmpstr(g_ptr_array_index(tracker.contents, 0), ==, "1:one\n");
	g_assert_cmpstr(g_ptr_array_index(tracker.contents, 1), ==, "3:three\n");
	g_assert_cmpuint(tracker.free_count, ==, 3);
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	writable_clear(&adapter);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

void register_config_persist_order_tests(void);
void register_config_persist_order_tests(void)
{
	g_test_add_func("/config-persist/retry-preserves-order",
			test_retry_preserves_snapshot_order);
	g_test_add_func("/config-persist/coalesce-keeps-newest-order",
			test_coalesced_snapshot_keeps_newest_order);
}
