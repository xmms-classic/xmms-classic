/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "config_persist.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef struct
{
	gchar *filename;
	gpointer snapshot;
	guint64 generation;
}
ConfigPersistJob;
struct ConfigPersistWriter
{
	const ConfigPersistFileOps *ops;
	gpointer ops_data;
	ConfigPersistSerializeFunc serialize;
	ConfigPersistFreeFunc free_snapshot;
	ConfigPersistNotifyFunc notify;
	gpointer notify_data;
	ConfigPersistCompleteFunc complete;
	gpointer complete_data;
	ConfigPersistErrorFunc error_detail;
	ConfigPersistPostWriteFunc post_write;
	gpointer post_write_data;
	GMutex lock;
	GCond cond;
	GThread *thread;
	ConfigPersistJob *queued;
	guint64 generation;
	guint64 completed_generation;
	guint64 completed_seq;
	gint64 retry_at;
	guint retry_attempt;
	guint retry_base_ms;
	guint retry_max_ms;
	gboolean writing;
	gboolean stop;
	gboolean shutting_down;
	gboolean shutdown_failed;
	gboolean last_ok;
	gchar *last_error;
};
guint config_persist_backoff_delay_ms(guint base_ms, guint max_ms,
				      guint attempt)
{
	guint64 delay;
	if (base_ms == 0)
		base_ms = 1;
	if (max_ms < base_ms)
		max_ms = base_ms;
	delay = base_ms;
	while (attempt > 0 && delay < max_ms)
	{
		delay *= 2;
		attempt--;
	}
	return (guint) MIN(delay, (guint64) max_ms);
}
static void persist_job_free(ConfigPersistWriter *writer,
			     ConfigPersistJob *job)
{
	if (!job)
		return;
	if (writer->free_snapshot)
		writer->free_snapshot(job->snapshot);
	g_free(job->filename);
	g_free(job);
}
static gpointer persist_worker(gpointer data)
{
	ConfigPersistWriter *writer = data;
	g_mutex_lock(&writer->lock);
	for (;;)
	{
		ConfigPersistJob *job;
		ConfigPersistNotifyFunc notify;
		gpointer notify_data;
		guint64 generation;
		gchar *buffer;
		gchar *error = NULL;
		gsize length = 0;
		gboolean ok;
		gboolean locked;
		while (!writer->stop)
		{
			gint64 now;
			if (writer->shutdown_failed)
			{
				g_cond_wait(&writer->cond, &writer->lock);
				continue;
			}
			if (!writer->queued)
			{
				g_cond_wait(&writer->cond, &writer->lock);
				continue;
			}
			if (writer->retry_at == 0)
				break;
			now = g_get_monotonic_time();
			if (now >= writer->retry_at)
			{
				writer->retry_at = 0;
				break;
			}
			g_cond_wait_until(&writer->cond, &writer->lock,
					  writer->retry_at);
		}
		if (writer->stop)
			break;
		job = writer->queued;
		writer->queued = NULL;
		writer->retry_at = 0;
		generation = job->generation;
		writer->writing = TRUE;
		g_mutex_unlock(&writer->lock);
		locked = TRUE;
#ifdef XMMS_CONFIG_PERSIST_TEST_HOOK
		if (!config_persist_test_run_hook("before-lock",
						  job->filename))
		{
			locked = FALSE;
			error = g_strdup("test-hook: failed");
			errno = EIO;
		}
		else
#endif
		if (writer->ops->lock_target)
		{
			gchar *lock_error = NULL;

			locked = writer->ops->lock_target(writer->ops_data,
							  job->filename,
							  &lock_error);
			if (!locked)
			{
				error = lock_error ? lock_error :
					g_strdup("lock-target: failed");
				errno = EIO;
			}
		}
		else if (writer->ops->lock)
			writer->ops->lock(writer->ops_data);
		if (locked)
		{
			buffer = writer->serialize(job->snapshot, &length);
			if (!buffer)
			{
				gchar *detail = writer->error_detail ?
					writer->error_detail(job->snapshot) :
					NULL;

				ok = FALSE;
				error = detail ? detail :
					g_strdup("serialize: failed");
				errno = EIO;
			}
			else
			{
				ok = config_persist_write_atomic(
					writer->ops, writer->ops_data,
					job->filename, buffer, length,
					&error);
				g_free(buffer);
			}
			if (ok && writer->post_write)
			{
				gchar *post_error = NULL;

				if (!writer->post_write(
					    writer->post_write_data,
					    job->filename, job->snapshot,
					    TRUE, &post_error))
				{
					ok = FALSE;
					g_free(error);
					error = post_error ? post_error :
						g_strdup("post-write: failed");
					errno = EIO;
				}
			}
			if (writer->ops->lock_target)
			{
				if (writer->ops->unlock_target)
					writer->ops->unlock_target(
						writer->ops_data,
						job->filename);
			}
			else if (writer->ops->unlock)
				writer->ops->unlock(writer->ops_data);
		}
		else
			ok = FALSE;
		if (writer->complete)
			writer->complete(writer->complete_data, job->snapshot,
					 ok, error);
		g_mutex_lock(&writer->lock);
		writer->writing = FALSE;
		writer->completed_generation = generation;
		writer->completed_seq++;
		writer->last_ok = ok;
		g_free(writer->last_error);
		writer->last_error = error;
		if (ok)
		{
			persist_job_free(writer, job);
			writer->retry_attempt = 0;
			writer->retry_at = 0;
		}
		else if (writer->generation == generation &&
			 !writer->queued)
		{
			writer->queued = job;
			if (writer->shutting_down)
			{
				writer->shutdown_failed = TRUE;
				writer->retry_at = 0;
			}
			else
			{
				guint delay = config_persist_backoff_delay_ms(
					writer->retry_base_ms,
					writer->retry_max_ms,
					writer->retry_attempt);
				if (writer->retry_attempt < 31)
					writer->retry_attempt++;
				writer->retry_at = g_get_monotonic_time() +
					(gint64) delay * 1000;
			}
		}
		else
		{
			persist_job_free(writer, job);
		}
		notify = writer->notify;
		notify_data = writer->notify_data;
		g_cond_broadcast(&writer->cond);
		g_mutex_unlock(&writer->lock);
		if (notify)
			notify(notify_data);
		g_mutex_lock(&writer->lock);
	}
	g_mutex_unlock(&writer->lock);
	return NULL;
}
ConfigPersistWriter *config_persist_writer_new(
	const ConfigPersistFileOps *ops, gpointer ops_data,
	ConfigPersistSerializeFunc serialize,
	ConfigPersistFreeFunc free_snapshot)
{
	ConfigPersistWriter *writer;
	g_return_val_if_fail(ops != NULL, NULL);
	g_return_val_if_fail(serialize != NULL, NULL);
	writer = g_new0(ConfigPersistWriter, 1);
	writer->ops = ops;
	writer->ops_data = ops_data;
	writer->serialize = serialize;
	writer->free_snapshot = free_snapshot;
	writer->last_ok = TRUE;
	writer->retry_base_ms = CONFIG_PERSIST_RETRY_BASE_MS;
	writer->retry_max_ms = CONFIG_PERSIST_RETRY_MAX_MS;
	g_mutex_init(&writer->lock);
	g_cond_init(&writer->cond);
	writer->thread = g_thread_new("config-persist", persist_worker,
				      writer);
	return writer;
}

void config_persist_writer_free(ConfigPersistWriter *writer)
{
	if (!writer)
		return;
	g_mutex_lock(&writer->lock);
	writer->stop = TRUE;
	g_cond_broadcast(&writer->cond);
	g_mutex_unlock(&writer->lock);
	g_thread_join(writer->thread);
	persist_job_free(writer, writer->queued);
	g_free(writer->last_error);
	g_mutex_clear(&writer->lock);
	g_cond_clear(&writer->cond);
	g_free(writer);
}

void config_persist_writer_set_retry_policy(ConfigPersistWriter *writer,
					    guint base_ms, guint max_ms)
{
	g_return_if_fail(writer != NULL);
	if (base_ms == 0)
		base_ms = 1;
	if (max_ms < base_ms)
		max_ms = base_ms;
	g_mutex_lock(&writer->lock);
	writer->retry_base_ms = base_ms;
	writer->retry_max_ms = max_ms;
	g_mutex_unlock(&writer->lock);
}

void config_persist_writer_set_notify(ConfigPersistWriter *writer,
				      ConfigPersistNotifyFunc notify,
				      gpointer data)
{
	g_return_if_fail(writer != NULL);
	g_mutex_lock(&writer->lock);
	writer->notify = notify;
	writer->notify_data = data;
	g_mutex_unlock(&writer->lock);
}

void config_persist_writer_set_complete(ConfigPersistWriter *writer,
					ConfigPersistCompleteFunc complete,
					gpointer data)
{
	g_return_if_fail(writer != NULL);
	g_mutex_lock(&writer->lock);
	writer->complete = complete;
	writer->complete_data = data;
	g_mutex_unlock(&writer->lock);
}

void config_persist_writer_set_error_detail(ConfigPersistWriter *writer,
					    ConfigPersistErrorFunc detail)
{
	g_return_if_fail(writer != NULL);
	g_mutex_lock(&writer->lock);
	writer->error_detail = detail;
	g_mutex_unlock(&writer->lock);
}

void config_persist_writer_set_post_write(ConfigPersistWriter *writer,
					  ConfigPersistPostWriteFunc post,
					  gpointer data)
{
	g_return_if_fail(writer != NULL);
	g_mutex_lock(&writer->lock);
	writer->post_write = post;
	writer->post_write_data = data;
	g_mutex_unlock(&writer->lock);
}

void config_persist_writer_submit(ConfigPersistWriter *writer,
				  const gchar *filename, gpointer snapshot)
{
	ConfigPersistJob *job;

	g_return_if_fail(writer != NULL);
	g_return_if_fail(filename != NULL);
	job = g_new0(ConfigPersistJob, 1);
	job->filename = g_strdup(filename);
	job->snapshot = snapshot;
	g_mutex_lock(&writer->lock);
	job->generation = ++writer->generation;
	if (writer->queued)
	{
		if (writer->queued->generation > writer->completed_generation)
			writer->completed_generation =
				writer->queued->generation;
		persist_job_free(writer, writer->queued);
	}
	writer->queued = job;
	writer->retry_at = 0;
	writer->retry_attempt = 0;
	writer->shutdown_failed = FALSE;
	g_cond_broadcast(&writer->cond);
	g_mutex_unlock(&writer->lock);
}

void config_persist_writer_shutdown_begin(ConfigPersistWriter *writer)
{
	g_return_if_fail(writer != NULL);
	g_mutex_lock(&writer->lock);
	writer->shutting_down = TRUE;
	writer->shutdown_failed = FALSE;
	if (writer->queued)
	{
		writer->retry_at = 0;
		writer->retry_attempt = 0;
	}
	g_cond_broadcast(&writer->cond);
	g_mutex_unlock(&writer->lock);
}

gboolean config_persist_writer_retry(ConfigPersistWriter *writer)
{
	gboolean queued;

	g_return_val_if_fail(writer != NULL, FALSE);
	g_mutex_lock(&writer->lock);
	queued = writer->queued != NULL;
	if (queued)
	{
		writer->shutdown_failed = FALSE;
		writer->retry_at = 0;
		writer->retry_attempt = 0;
		g_cond_broadcast(&writer->cond);
	}
	g_mutex_unlock(&writer->lock);
	return queued;
}

gboolean config_persist_writer_flush(ConfigPersistWriter *writer)
{
	gboolean ok;
	guint64 target;
	guint64 start_seq;

	g_return_val_if_fail(writer != NULL, FALSE);
	g_mutex_lock(&writer->lock);
	if (!writer->writing && !writer->queued)
	{
		ok = writer->last_ok;
		g_mutex_unlock(&writer->lock);
		return ok;
	}
	if (writer->queued)
	{
		writer->retry_at = 0;
		writer->retry_attempt = 0;
	}
	target = writer->generation;
	start_seq = writer->completed_seq;
	writer->shutdown_failed = FALSE;
	g_cond_broadcast(&writer->cond);
	while (!(writer->completed_seq > start_seq &&
		 writer->completed_generation >= target))
		g_cond_wait(&writer->cond, &writer->lock);
	ok = writer->last_ok;
	g_mutex_unlock(&writer->lock);
	return ok;
}

gboolean config_persist_writer_pending(ConfigPersistWriter *writer)
{
	gboolean pending;

	g_return_val_if_fail(writer != NULL, FALSE);
	g_mutex_lock(&writer->lock);
	pending = writer->writing ||
		(writer->queued != NULL && !writer->shutdown_failed);
	g_mutex_unlock(&writer->lock);
	return pending;
}

gboolean config_persist_writer_writing(ConfigPersistWriter *writer)
{
	gboolean writing;

	g_return_val_if_fail(writer != NULL, FALSE);
	g_mutex_lock(&writer->lock);
	writing = writer->writing;
	g_mutex_unlock(&writer->lock);
	return writing;
}

gboolean config_persist_writer_last_ok(ConfigPersistWriter *writer)
{
	gboolean ok;

	g_return_val_if_fail(writer != NULL, FALSE);
	g_mutex_lock(&writer->lock);
	ok = writer->last_ok;
	g_mutex_unlock(&writer->lock);
	return ok;
}

gchar *config_persist_writer_dup_error(ConfigPersistWriter *writer)
{
	gchar *error;

	g_return_val_if_fail(writer != NULL, NULL);
	g_mutex_lock(&writer->lock);
	error = g_strdup(writer->last_error);
	g_mutex_unlock(&writer->lock);
	return error;
}
