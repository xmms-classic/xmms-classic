/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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

#include "jtf_prepare.h"
#include <string.h>

typedef struct
{
	guint64 generation;
	gchar *query;
	gboolean sort;
} PrepareJob;

typedef struct
{
	JtfPrepare *prepare;
	JtfPreparedResult *result;
} PrepareDelivery;

struct _JtfPrepare
{
	gint ref_count;
	GMutex lock;
	GCond cond;
	GThread *thread;
	GMainContext *main_context;
	gboolean stop;
	gboolean destroyed;
	guint64 latest_generation;
	PrepareJob *pending;
	GCancellable *active_cancel;
	JtfPrepareSnapshotFunc snapshot;
	gpointer snapshot_data;
	GDestroyNotify snapshot_data_destroy;
	JtfPrepareCallback callback;
	gpointer callback_data;
	GDestroyNotify callback_data_destroy;
};

static void rows_free(GPtrArray *rows)
{
	if (rows)
		g_ptr_array_free(rows, TRUE);
}

static void prepare_job_free(PrepareJob *job)
{
	if (!job)
		return;
	g_free(job->query);
	g_free(job);
}

static void prepare_ref(JtfPrepare *prepare)
{
	g_atomic_int_inc(&prepare->ref_count);
}

static void prepare_unref(JtfPrepare *prepare)
{
	if (!g_atomic_int_dec_and_test(&prepare->ref_count))
		return;
	g_main_context_unref(prepare->main_context);
	g_mutex_clear(&prepare->lock);
	g_cond_clear(&prepare->cond);
	g_free(prepare);
}

void jtf_prepared_result_free(JtfPreparedResult *result)
{
	if (!result)
		return;
	rows_free(result->rows);
	if (result->positions)
		g_array_free(result->positions, TRUE);
	g_free(result);
}

guint jtf_prepared_result_length(const JtfPreparedResult *result)
{
	return result && result->positions ? result->positions->len : 0;
}

const PlaylistRow *jtf_prepared_result_row_at(const JtfPreparedResult *result,
					      guint index)
{
	guint row_index;

	if (!result || !result->positions || index >= result->positions->len)
		return NULL;
	row_index = g_array_index(result->positions, guint, index);
	if (!result->rows || row_index >= result->rows->len)
		return NULL;
	return g_ptr_array_index(result->rows, row_index);
}

static gint compare_rows(const JtfPreparedResult *result, guint a, guint b)
{
	const PlaylistRow *ra = g_ptr_array_index(result->rows, a);
	const PlaylistRow *rb = g_ptr_array_index(result->rows, b);
	gint cmp;

	cmp = strcmp(ra->title ? ra->title : "", rb->title ? rb->title : "");
	if (cmp)
		return cmp;
	if (ra->position < rb->position)
		return -1;
	if (ra->position > rb->position)
		return 1;
	return 0;
}

static gboolean sort_positions(JtfPreparedResult *result,
			       GCancellable *cancellable, GError **error)
{
	guint n = result->positions->len;
	guint *src, *dst, *tmp, *scratch;
	guint width, i;

	if (n < 2)
		return TRUE;
	src = (guint *) result->positions->data;
	scratch = g_new(guint, n);
	dst = scratch;
	for (width = 1; width < n; width *= 2)
	{
		if (cancellable &&
		    g_cancellable_set_error_if_cancelled(cancellable, error))
		{
			g_free(scratch);
			return FALSE;
		}
		for (i = 0; i < n; i += width * 2)
		{
			guint left = i;
			guint mid = MIN(i + width, n);
			guint right = MIN(i + width * 2, n);
			guint out = i;
			guint l = left, r = mid;
			guint steps = 0;

			while (l < mid && r < right)
			{
				if (cancellable && ((++steps & 1023) == 0) &&
				    g_cancellable_set_error_if_cancelled(cancellable,
									  error))
				{
					g_free(scratch);
					return FALSE;
				}
				if (compare_rows(result, src[l], src[r]) <= 0)
					dst[out++] = src[l++];
				else
					dst[out++] = src[r++];
			}
			while (l < mid)
				dst[out++] = src[l++];
			while (r < right)
				dst[out++] = src[r++];
		}
		tmp = src;
		src = dst;
		dst = tmp;
	}
	memcpy(result->positions->data, src, n * sizeof(guint));
	g_free(scratch);
	return TRUE;
}

static JtfPreparedResult *run_job(JtfPrepare *prepare, PrepareJob *job,
				  GCancellable *cancellable)
{
	JtfPreparedResult *result;
	JtfSearchEntry *entries;
	GPtrArray *rows;
	GArray *positions;
	GError *error = NULL;
	guint i;

	if (g_cancellable_set_error_if_cancelled(cancellable, &error))
		return NULL;
	rows = prepare->snapshot(prepare->snapshot_data, cancellable);
	if (!rows || g_cancellable_set_error_if_cancelled(cancellable, &error))
	{
		g_clear_error(&error);
		rows_free(rows);
		return NULL;
	}
	entries = g_new(JtfSearchEntry, rows->len ? rows->len : 1);
	for (i = 0; i < rows->len; i++)
	{
		PlaylistRow *row = g_ptr_array_index(rows, i);

		entries[i].title = row->title;
		entries[i].filename = row->filename;
	}
	positions = jtf_search_positions_cancellable(entries, rows->len,
						     job->query, cancellable,
						     &error);
	g_free(entries);
	if (!positions)
	{
		g_clear_error(&error);
		rows_free(rows);
		return NULL;
	}
	result = g_new0(JtfPreparedResult, 1);
	result->generation = job->generation;
	result->rows = rows;
	result->positions = positions;
	if (job->sort)
	{
		if (!sort_positions(result, cancellable, &error))
		{
			g_clear_error(&error);
			jtf_prepared_result_free(result);
			return NULL;
		}
		result->sorted = TRUE;
	}
	return result;
}

static gboolean deliver_result(gpointer data)
{
	PrepareDelivery *delivery = data;
	JtfPrepare *prepare = delivery->prepare;
	JtfPreparedResult *result = delivery->result;
	JtfPrepareCallback callback;
	gpointer callback_data;

	g_mutex_lock(&prepare->lock);
	if (!prepare->destroyed &&
	    result->generation == prepare->latest_generation)
	{
		callback = prepare->callback;
		callback_data = prepare->callback_data;
	}
	else
	{
		callback = NULL;
		callback_data = NULL;
	}
	g_mutex_unlock(&prepare->lock);

	if (callback)
		callback(result, callback_data);
	else
		jtf_prepared_result_free(result);
	prepare_unref(prepare);
	g_free(delivery);
	return G_SOURCE_REMOVE;
}

static gpointer prepare_worker(gpointer data)
{
	JtfPrepare *prepare = data;

	for (;;)
	{
		PrepareJob *job;
		GCancellable *cancellable;
		JtfPreparedResult *result;
		gboolean stale;

		g_mutex_lock(&prepare->lock);
		while (!prepare->stop && !prepare->pending)
			g_cond_wait(&prepare->cond, &prepare->lock);
		if (prepare->stop)
		{
			g_mutex_unlock(&prepare->lock);
			break;
		}
		job = prepare->pending;
		prepare->pending = NULL;
		g_clear_object(&prepare->active_cancel);
		prepare->active_cancel = g_cancellable_new();
		cancellable = g_object_ref(prepare->active_cancel);
		g_mutex_unlock(&prepare->lock);

		result = run_job(prepare, job, cancellable);

		g_mutex_lock(&prepare->lock);
		g_clear_object(&prepare->active_cancel);
		stale = prepare->destroyed ||
			g_cancellable_is_cancelled(cancellable) ||
			!result ||
			result->generation != prepare->latest_generation;
		g_mutex_unlock(&prepare->lock);
		g_clear_object(&cancellable);
		prepare_job_free(job);

		if (stale)
		{
			jtf_prepared_result_free(result);
			continue;
		}
		{
			PrepareDelivery *delivery = g_new0(PrepareDelivery, 1);

			prepare_ref(prepare);
			delivery->prepare = prepare;
			delivery->result = result;
			g_main_context_invoke_full(prepare->main_context,
						   G_PRIORITY_DEFAULT_IDLE,
						   deliver_result, delivery,
						   NULL);
		}
	}
	return NULL;
}

JtfPrepare *jtf_prepare_new(JtfPrepareSnapshotFunc snapshot,
			    gpointer snapshot_data,
			    GDestroyNotify snapshot_data_destroy,
			    JtfPrepareCallback callback,
			    gpointer callback_data,
			    GDestroyNotify callback_data_destroy)
{
	JtfPrepare *prepare = g_new0(JtfPrepare, 1);

	prepare->ref_count = 1;
	g_mutex_init(&prepare->lock);
	g_cond_init(&prepare->cond);
	prepare->main_context = g_main_context_ref_thread_default();
	prepare->snapshot = snapshot;
	prepare->snapshot_data = snapshot_data;
	prepare->snapshot_data_destroy = snapshot_data_destroy;
	prepare->callback = callback;
	prepare->callback_data = callback_data;
	prepare->callback_data_destroy = callback_data_destroy;
	prepare->thread = g_thread_new("jtf-prepare", prepare_worker, prepare);
	return prepare;
}

void jtf_prepare_submit(JtfPrepare *prepare, guint64 generation,
			const gchar *query, gboolean sort)
{
	PrepareJob *job;

	if (!prepare)
		return;
	job = g_new0(PrepareJob, 1);
	job->generation = generation;
	job->query = g_strdup(query ? query : "");
	job->sort = sort;
	g_mutex_lock(&prepare->lock);
	if (prepare->destroyed)
	{
		g_mutex_unlock(&prepare->lock);
		prepare_job_free(job);
		return;
	}
	prepare->latest_generation = generation;
	if (prepare->active_cancel)
		g_cancellable_cancel(prepare->active_cancel);
	prepare_job_free(prepare->pending);
	prepare->pending = job;
	g_cond_signal(&prepare->cond);
	g_mutex_unlock(&prepare->lock);
}

void jtf_prepare_free(JtfPrepare *prepare)
{
	if (!prepare)
		return;
	g_mutex_lock(&prepare->lock);
	prepare->destroyed = TRUE;
	prepare->stop = TRUE;
	prepare_job_free(prepare->pending);
	prepare->pending = NULL;
	if (prepare->active_cancel)
		g_cancellable_cancel(prepare->active_cancel);
	g_cond_signal(&prepare->cond);
	g_mutex_unlock(&prepare->lock);
	if (prepare->thread)
	{
		g_thread_join(prepare->thread);
		prepare->thread = NULL;
	}
	if (prepare->snapshot_data_destroy)
		prepare->snapshot_data_destroy(prepare->snapshot_data);
	if (prepare->callback_data_destroy)
		prepare->callback_data_destroy(prepare->callback_data);
	prepare->callback = NULL;
	prepare->callback_data = NULL;
	prepare_unref(prepare);
}
