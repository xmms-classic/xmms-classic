/*
 * Support adapters for configuration persistence tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_TEST_CONFIG_PERSIST_SUPPORT_H
#define XMMS_TEST_CONFIG_PERSIST_SUPPORT_H

#include <errno.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/stat.h>

#include "xmms/config_persist.h"

typedef struct
{
	GMutex lock;
	GThread *thread;
	GPtrArray *contents;
	guint free_count;
}
SerializeTracker;

typedef struct
{
	gchar *text;
	SerializeTracker *tracker;
}
TestSnapshot;

static gchar *test_serialize(gpointer data, gsize *length)
{
	TestSnapshot *snapshot = data;
	SerializeTracker *tracker = snapshot->tracker;

	g_mutex_lock(&tracker->lock);
	g_ptr_array_add(tracker->contents, g_strdup(snapshot->text));
	tracker->thread = g_thread_self();
	g_mutex_unlock(&tracker->lock);
	if (length)
		*length = strlen(snapshot->text);
	return g_strdup(snapshot->text);
}

static void test_free_snapshot(gpointer data)
{
	TestSnapshot *snapshot = data;
	SerializeTracker *tracker = snapshot->tracker;

	g_mutex_lock(&tracker->lock);
	tracker->free_count++;
	g_mutex_unlock(&tracker->lock);
	g_free(snapshot->text);
	g_free(snapshot);
}

static void tracker_init(SerializeTracker *tracker)
{
	g_mutex_init(&tracker->lock);
	tracker->thread = NULL;
	tracker->contents = g_ptr_array_new_with_free_func(g_free);
	tracker->free_count = 0;
}

static void tracker_clear(SerializeTracker *tracker)
{
	g_ptr_array_free(tracker->contents, TRUE);
	g_mutex_clear(&tracker->lock);
}


static gpointer snapshot_new(SerializeTracker *tracker, const gchar *text)
{
	TestSnapshot *snapshot = g_new0(TestSnapshot, 1);

	snapshot->text = g_strdup(text);
	snapshot->tracker = tracker;
	return snapshot;
}

typedef struct
{
	ConfigPersistFileOps ops;
	GMutex lock;
	GCond cond;
	gboolean hold_next;
	guint entered;
	guint released;
	gsize max_chunk;
	guint write_calls;
	guint rename_calls;
	guint fsync_parent_calls;
	GPtrArray *temp_paths;
}
WritableAdapter;

static const ConfigPersistFileOps *base_ops(void)
{
	return config_persist_default_file_ops();
}

static gint writable_create_temp(gpointer data, const gchar *filename,
				 gchar **temp_path)
{
	WritableAdapter *adapter = data;
	gint fd = base_ops()->create_temp(NULL, filename, temp_path);

	if (fd >= 0)
	{
		g_mutex_lock(&adapter->lock);
		g_ptr_array_add(adapter->temp_paths, g_strdup(*temp_path));
		g_mutex_unlock(&adapter->lock);
	}
	return fd;
}

static gssize writable_write_fd(gpointer data, gint fd,
				const gchar *buffer, gsize length)
{
	WritableAdapter *adapter = data;
	gsize chunk = length;

	g_mutex_lock(&adapter->lock);
	adapter->write_calls++;
	if (adapter->hold_next)
	{
		adapter->hold_next = FALSE;
		adapter->entered++;
		g_cond_broadcast(&adapter->cond);
		while (adapter->released < adapter->entered)
			g_cond_wait(&adapter->cond, &adapter->lock);
	}
	g_mutex_unlock(&adapter->lock);
	if (adapter->max_chunk > 0 && chunk > adapter->max_chunk)
		chunk = adapter->max_chunk;
	return base_ops()->write_fd(NULL, fd, buffer, chunk);
}

static gboolean writable_rename_path(gpointer data, const gchar *from,
				     const gchar *to)
{
	WritableAdapter *adapter = data;

	g_mutex_lock(&adapter->lock);
	adapter->rename_calls++;
	g_mutex_unlock(&adapter->lock);
	return base_ops()->rename_path(NULL, from, to);
}

static gboolean writable_fsync_parent(gpointer data, const gchar *filename)
{
	WritableAdapter *adapter = data;

	g_mutex_lock(&adapter->lock);
	adapter->fsync_parent_calls++;
	g_mutex_unlock(&adapter->lock);
	return base_ops()->fsync_parent(NULL, filename);
}

static void writable_init(WritableAdapter *adapter)
{
	memset(adapter, 0, sizeof (*adapter));
	adapter->ops = *base_ops();
	adapter->ops.create_temp = writable_create_temp;
	adapter->ops.write_fd = writable_write_fd;
	adapter->ops.rename_path = writable_rename_path;
	adapter->ops.fsync_parent = writable_fsync_parent;
	g_mutex_init(&adapter->lock);
	g_cond_init(&adapter->cond);
	adapter->temp_paths = g_ptr_array_new_with_free_func(g_free);
}

static void writable_clear(WritableAdapter *adapter)
{
	g_ptr_array_free(adapter->temp_paths, TRUE);
	g_cond_clear(&adapter->cond);
	g_mutex_clear(&adapter->lock);
}

static void writable_arm_delay(WritableAdapter *adapter)
{
	g_mutex_lock(&adapter->lock);
	adapter->hold_next = TRUE;
	g_mutex_unlock(&adapter->lock);
}

static void writable_release_one(WritableAdapter *adapter)
{
	g_mutex_lock(&adapter->lock);
	if (adapter->released < adapter->entered)
		adapter->released++;
	g_cond_broadcast(&adapter->cond);
	g_mutex_unlock(&adapter->lock);
}

static gboolean writable_wait_entered(WritableAdapter *adapter, guint target)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	gboolean ok;

	g_mutex_lock(&adapter->lock);
	while (adapter->entered < target &&
	       g_get_monotonic_time() < deadline)
		g_cond_wait_until(&adapter->cond, &adapter->lock, deadline);
	ok = adapter->entered >= target;
	g_mutex_unlock(&adapter->lock);
	return ok;
}

typedef enum
{
	FAIL_NONE,
	FAIL_CHMOD,
	FAIL_WRITE,
	FAIL_FSYNC,
	FAIL_CLOSE,
	FAIL_RENAME,
	FAIL_FSYNC_PARENT,
	FAIL_TEMP,
	FAIL_STAT
}
FailPoint;

typedef struct
{
	ConfigPersistFileOps ops;
	FailPoint fail_point;
	gint fail_errno;
}
FailingAdapter;

static gboolean failing_should_fail(FailingAdapter *adapter, FailPoint point)
{
	return adapter->fail_point == point;
}

static gboolean failing_target_mode(gpointer data, const gchar *filename,
				    guint *mode)
{
	FailingAdapter *adapter = data;

	if (failing_should_fail(adapter, FAIL_STAT))
	{
		errno = EACCES;
		return FALSE;
	}
	return base_ops()->target_mode(NULL, filename, mode);
}

static gint failing_create_temp(gpointer data, const gchar *filename,
				gchar **temp_path)
{
	FailingAdapter *adapter = data;

	if (failing_should_fail(adapter, FAIL_TEMP))
	{
		errno = EACCES;
		return -1;
	}
	return base_ops()->create_temp(NULL, filename, temp_path);
}

static gboolean failing_chmod_fd(gpointer data, gint fd, guint mode)
{
	FailingAdapter *adapter = data;

	if (failing_should_fail(adapter, FAIL_CHMOD))
	{
		errno = EPERM;
		return FALSE;
	}
	return base_ops()->chmod_fd(NULL, fd, mode);
}

static gssize failing_write_fd(gpointer data, gint fd,
			       const gchar *buffer, gsize length)
{
	FailingAdapter *adapter = data;

	if (failing_should_fail(adapter, FAIL_WRITE))
	{
		errno = EIO;
		return -1;
	}
	return base_ops()->write_fd(NULL, fd, buffer, length);
}

static gboolean failing_fsync_fd(gpointer data, gint fd)
{
	FailingAdapter *adapter = data;

	if (failing_should_fail(adapter, FAIL_FSYNC))
	{
		errno = EIO;
		return FALSE;
	}
	return base_ops()->fsync_fd(NULL, fd);
}

static gboolean failing_close_fd(gpointer data, gint fd)
{
	FailingAdapter *adapter = data;
	gboolean ok = base_ops()->close_fd(NULL, fd);

	if (failing_should_fail(adapter, FAIL_CLOSE))
	{
		errno = EIO;
		return FALSE;
	}
	return ok;
}

static gboolean failing_rename_path(gpointer data, const gchar *from,
				    const gchar *to)
{
	FailingAdapter *adapter = data;

	if (failing_should_fail(adapter, FAIL_RENAME))
	{
		errno = EIO;
		return FALSE;
	}
	return base_ops()->rename_path(NULL, from, to);
}

static gboolean failing_fsync_parent(gpointer data, const gchar *filename)
{
	FailingAdapter *adapter = data;

	if (failing_should_fail(adapter, FAIL_FSYNC_PARENT))
	{
		errno = EIO;
		return FALSE;
	}
	return base_ops()->fsync_parent(NULL, filename);
}

static void failing_init(FailingAdapter *adapter)
{
	memset(adapter, 0, sizeof (*adapter));
	adapter->ops = *base_ops();
	adapter->ops.target_mode = failing_target_mode;
	adapter->ops.create_temp = failing_create_temp;
	adapter->ops.chmod_fd = failing_chmod_fd;
	adapter->ops.write_fd = failing_write_fd;
	adapter->ops.fsync_fd = failing_fsync_fd;
	adapter->ops.close_fd = failing_close_fd;
	adapter->ops.rename_path = failing_rename_path;
	adapter->ops.fsync_parent = failing_fsync_parent;
	adapter->fail_point = FAIL_NONE;
	adapter->fail_errno = 0;
}

static gchar *make_dir(void)
{
	gchar *dir = g_dir_make_tmp("xmms-config-persist-XXXXXX", NULL);

	g_assert_nonnull(dir);
	return dir;
}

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

static gchar *read_text(const gchar *path)
{
	gchar *text = NULL;

	gboolean ok = g_file_get_contents(path, &text, NULL, NULL);

	g_assert_true(ok);
	return text;
}

static void assert_clean_dir(const gchar *dir, const gchar *filename,
			     GPtrArray *temp_paths)
{
	GDir *handle = g_dir_open(dir, 0, NULL);
	const gchar *name;
	guint count = 0;
	guint i;

	g_assert_nonnull(handle);
	while ((name = g_dir_read_name(handle)) != NULL)
	{
		g_assert_cmpstr(name, ==, filename);
		count++;
	}
	g_dir_close(handle);
	g_assert_cmpuint(count, ==, 1);
	if (temp_paths)
	{
		for (i = 0; i < temp_paths->len; i++)
		{
			const gchar *temp = g_ptr_array_index(temp_paths, i);
			gboolean exists = g_file_test(temp, G_FILE_TEST_EXISTS);

			g_assert_false(exists);
		}
	}
}

static ConfigPersistWriter *make_writer(const ConfigPersistFileOps *ops,
					gpointer data,
					SerializeTracker *tracker)
{
	return config_persist_writer_new(ops, data, test_serialize,
					 test_free_snapshot);
}

#endif
