#include "work.h"

#include "work_internal.h"

#include <string.h>

struct XmmsWork
{
	gint refs;
	GMainContext *context;
	gboolean closed;
	guint active;
	guint queued;
};

struct XmmsWorkTask
{
	XmmsWork *work;
	gchar *name;
	XmmsWorkPriority priority;
	XmmsWorkFunc run;
	gpointer run_data;
	GDestroyNotify run_data_free;
	XmmsWorkResultFree result_free;
	XmmsWorkDone done;
	gpointer done_data;
	GDestroyNotify done_free;
	GCancellable *cancel;
	GCancellable *external;
	gulong external_id;
	gpointer result;
	GSource *source;
	GList *active_link;
};

static GMutex pool_lock;
static GCond pool_cond;
static GQueue pool_queue;
static GQueue pool_deliveries;
static GList *pool_active_tasks;
static GList *pool_works;
static GThread *pool_threads[XMMS_WORK_MAX_ACTIVE];
static guint pool_thread_count;
static guint pool_active;
static gboolean pool_shutdown;
static XmmsWorkTraceBegin trace_begin;
static XmmsWorkTraceEnd trace_end;
static gpointer trace_data;

static void enqueue_task_locked(XmmsWorkTask *task)
{
	if (task->priority == XMMS_WORK_PRIORITY_BULK ||
	    pool_queue.length == 0)
	{
		g_queue_push_tail(&pool_queue, task);
		return;
	}
	for (GList *node = pool_queue.head; node; node = node->next)
	{
		XmmsWorkTask *queued = node->data;

		if (queued->priority == XMMS_WORK_PRIORITY_BULK)
		{
			g_queue_insert_before(&pool_queue, node, task);
			return;
		}
	}
	g_queue_push_tail(&pool_queue, task);
}

static void work_ref_locked(XmmsWork *work)
{
	work->refs++;
}

static void work_unref_locked(XmmsWork *work)
{
	work->refs--;
	if (work->refs > 0)
		return;
	pool_works = g_list_remove(pool_works, work);
	g_clear_pointer(&work->context, g_main_context_unref);
	g_free(work);
}

static void work_unref(XmmsWork *work)
{
	g_mutex_lock(&pool_lock);
	work_unref_locked(work);
	g_mutex_unlock(&pool_lock);
}

static void task_cleanup(XmmsWorkTask *task)
{
	if (!task)
		return;
	if (task->external)
	{
		if (task->external_id)
			g_cancellable_disconnect(task->external,
						 task->external_id);
		g_clear_object(&task->external);
	}
	g_clear_object(&task->cancel);
	if (task->result && task->result_free)
		task->result_free(task->result);
	if (task->run_data_free)
		task->run_data_free(task->run_data);
	if (task->done_free)
		task->done_free(task->done_data);
	g_free(task->name);
	work_unref(task->work);
	g_free(task);
}

static void external_cancelled(GCancellable *source, gpointer data)
{
	(void) source;
	g_cancellable_cancel(data);
}

static gboolean deliver_task(gpointer data)
{
	XmmsWorkTask *task = data;
	gboolean drop;

	g_mutex_lock(&pool_lock);
	g_queue_remove(&pool_deliveries, task);
	task->source = NULL;
	drop = pool_shutdown || task->work->closed ||
	       g_cancellable_is_cancelled(task->cancel);
	g_mutex_unlock(&pool_lock);

	if (!drop && task->done)
		task->done(task->result, task->done_data);
	task_cleanup(task);
	return G_SOURCE_REMOVE;
}

static gpointer work_thread(gpointer data)
{
	(void) data;
	for (;;)
	{
		XmmsWorkTask *task;
		XmmsWork *work;
		gpointer result = NULL;
		gboolean drop;
		XmmsWorkTraceBegin begin;
		XmmsWorkTraceEnd end;
		gpointer user_data;
		gint64 span = 0;

		g_mutex_lock(&pool_lock);
		while (!pool_shutdown && pool_queue.length == 0)
			g_cond_wait(&pool_cond, &pool_lock);
		if (pool_shutdown && pool_queue.length == 0)
		{
			g_mutex_unlock(&pool_lock);
			break;
		}
		task = g_queue_pop_head(&pool_queue);
		work = task->work;
		work->queued--;
		pool_active++;
		work->active++;
		task->active_link = pool_active_tasks = g_list_prepend(
			pool_active_tasks, task);
		drop = work->closed || g_cancellable_is_cancelled(task->cancel);
		begin = trace_begin;
		end = trace_end;
		user_data = trace_data;
		g_mutex_unlock(&pool_lock);

		if (!drop)
		{
			if (begin)
				span = begin(task->name, user_data);
			result = task->run(task->run_data, task->cancel);
			if (span && end)
				end(task->name, span, user_data);
		}

		g_mutex_lock(&pool_lock);
		pool_active_tasks = g_list_remove(pool_active_tasks, task);
		task->active_link = NULL;
		pool_active--;
		work->active--;
		drop = drop || pool_shutdown || work->closed ||
		       g_cancellable_is_cancelled(task->cancel);
		if (!drop)
		{
			GSource *source = g_idle_source_new();

			task->result = result;
			g_source_set_priority(source,
				task->priority == XMMS_WORK_PRIORITY_BULK ?
					G_PRIORITY_LOW :
					G_PRIORITY_DEFAULT_IDLE);
			g_source_set_callback(source, deliver_task, task, NULL);
			g_queue_push_tail(&pool_deliveries, task);
			task->source = source;
			g_source_attach(source, work->context);
			g_source_unref(source);
			g_cond_broadcast(&pool_cond);
			g_mutex_unlock(&pool_lock);
		}
		else
		{
			g_cond_broadcast(&pool_cond);
			g_mutex_unlock(&pool_lock);
			if (result && task->result_free)
				task->result_free(result);
			task->result = NULL;
			task_cleanup(task);
		}
	}
	return NULL;
}

static void ensure_workers_locked(void)
{
	while (pool_thread_count < XMMS_WORK_MAX_ACTIVE)
	{
		pool_threads[pool_thread_count] =
			g_thread_new("xmms-work", work_thread, NULL);
		pool_thread_count++;
	}
}

XmmsWork *xmms_work_new(GMainContext *context)
{
	XmmsWork *work = g_new0(XmmsWork, 1);

	work->refs = 1;
	work->context = context ? g_main_context_ref(context) :
		g_main_context_ref_thread_default();
	g_mutex_lock(&pool_lock);
	pool_works = g_list_prepend(pool_works, work);
	g_mutex_unlock(&pool_lock);
	return work;
}

void xmms_work_close(XmmsWork *work)
{
	GList *dropped = NULL;
	GList *node;

	if (!work)
		return;
	g_mutex_lock(&pool_lock);
	if (!work->closed)
	{
		work->closed = TRUE;
		for (node = pool_queue.head; node;)
		{
			GList *next = node->next;
			XmmsWorkTask *task = node->data;

			if (task->work == work)
			{
				g_queue_delete_link(&pool_queue, node);
				work->queued--;
				dropped = g_list_prepend(dropped, task);
			}
			node = next;
		}
		for (node = pool_active_tasks; node; node = node->next)
		{
			XmmsWorkTask *task = node->data;

			if (task->work == work)
				g_cancellable_cancel(task->cancel);
		}
		g_cond_broadcast(&pool_cond);
	}
	g_mutex_unlock(&pool_lock);
	for (node = dropped; node; node = node->next)
		task_cleanup(node->data);
	g_list_free(dropped);
}

void xmms_work_free(XmmsWork *work)
{
	if (!work)
		return;
	xmms_work_close(work);
	work_unref(work);
}

gboolean xmms_work_is_closed(XmmsWork *work)
{
	gboolean closed;

	g_mutex_lock(&pool_lock);
	closed = !work || work->closed;
	g_mutex_unlock(&pool_lock);
	return closed;
}

static gboolean work_submit(XmmsWork *work, XmmsWorkPriority priority,
			    const gchar *name, XmmsWorkFunc run,
			    gpointer run_data, GDestroyNotify run_data_free,
			    XmmsWorkResultFree result_free,
			    XmmsWorkDone done, gpointer done_data,
			    GDestroyNotify done_free, GCancellable *cancel)
{
	XmmsWorkTask *task;
	gboolean ok = TRUE;

	if (!work || !run)
		return FALSE;
	task = g_new0(XmmsWorkTask, 1);
	task->work = work;
	task->name = g_strdup(name ? name : "work");
	task->priority = priority;
	task->run = run;
	task->run_data = run_data;
	task->run_data_free = run_data_free;
	task->result_free = result_free;
	task->done = done;
	task->done_data = done_data;
	task->done_free = done_free;
	task->cancel = g_cancellable_new();
	if (cancel)
	{
		task->external = g_object_ref(cancel);
		task->external_id = g_cancellable_connect(cancel,
			G_CALLBACK(external_cancelled), task->cancel, NULL);
	}
	g_mutex_lock(&pool_lock);
	if (work->closed || pool_queue.length >= XMMS_WORK_MAX_QUEUED)
		ok = FALSE;
	else
	{
		work_ref_locked(work);
		work->queued++;
		ensure_workers_locked();
		enqueue_task_locked(task);
		g_cond_signal(&pool_cond);
	}
	g_mutex_unlock(&pool_lock);
	if (!ok)
	{
		if (task->external)
		{
			if (task->external_id)
				g_cancellable_disconnect(task->external,
							 task->external_id);
			g_clear_object(&task->external);
		}
		g_clear_object(&task->cancel);
		g_free(task->name);
		g_free(task);
	}
	return ok;
}

gboolean xmms_work_submit(XmmsWork *work, const gchar *name,
			  XmmsWorkFunc run,
			  gpointer run_data, GDestroyNotify run_data_free,
			  XmmsWorkResultFree result_free,
			  XmmsWorkDone done, gpointer done_data,
			  GDestroyNotify done_free,
			  GCancellable *cancel)
{
	return work_submit(work, XMMS_WORK_PRIORITY_DEFAULT, name, run,
			   run_data, run_data_free, result_free, done,
			   done_data, done_free, cancel);
}

gboolean xmms_work_submit_bulk(XmmsWork *work, const gchar *name,
			       XmmsWorkFunc run,
			       gpointer run_data,
			       GDestroyNotify run_data_free,
			       XmmsWorkResultFree result_free,
			       XmmsWorkDone done, gpointer done_data,
			       GDestroyNotify done_free,
			       GCancellable *cancel)
{
	return work_submit(work, XMMS_WORK_PRIORITY_BULK, name, run,
			   run_data, run_data_free, result_free, done,
			   done_data, done_free, cancel);
}

guint xmms_work_active(XmmsWork *work)
{
	guint active;

	g_mutex_lock(&pool_lock);
	active = work ? work->active : 0;
	g_mutex_unlock(&pool_lock);
	return active;
}

guint xmms_work_queued(XmmsWork *work)
{
	guint queued;

	g_mutex_lock(&pool_lock);
	queued = work ? work->queued : 0;
	g_mutex_unlock(&pool_lock);
	return queued;
}

void xmms_work_set_trace(XmmsWorkTraceBegin begin, XmmsWorkTraceEnd end,
			 gpointer data)
{
	g_mutex_lock(&pool_lock);
	trace_begin = begin;
	trace_end = end;
	trace_data = data;
	g_mutex_unlock(&pool_lock);
}

void xmms_work_shutdown_all(void)
{
	GList *dropped = NULL;
	GList *deliveries = NULL;
	GList *node;
	GThread *threads[XMMS_WORK_MAX_ACTIVE];
	guint thread_count;

	xmms_work_shutdown_windows();

	g_mutex_lock(&pool_lock);
	for (node = pool_works; node; node = node->next)
		((XmmsWork *) node->data)->closed = TRUE;
	while (pool_queue.length > 0)
	{
		XmmsWorkTask *task = g_queue_pop_head(&pool_queue);

		task->work->queued--;
		dropped = g_list_prepend(dropped, task);
	}
	for (node = pool_active_tasks; node; node = node->next)
		g_cancellable_cancel(((XmmsWorkTask *) node->data)->cancel);
	pool_shutdown = TRUE;
	while (pool_deliveries.length > 0)
	{
		XmmsWorkTask *task = g_queue_pop_head(&pool_deliveries);

		if (task->source)
		{
			g_source_destroy(task->source);
			task->source = NULL;
		}
		deliveries = g_list_prepend(deliveries, task);
	}
	g_cond_broadcast(&pool_cond);
	while (pool_active > 0)
		g_cond_wait(&pool_cond, &pool_lock);
	thread_count = pool_thread_count;
	memcpy(threads, pool_threads, sizeof (threads));
	pool_thread_count = 0;
	g_mutex_unlock(&pool_lock);

	for (guint i = 0; i < thread_count; i++)
		g_thread_join(threads[i]);
	for (node = dropped; node; node = node->next)
		task_cleanup(node->data);
	g_list_free(dropped);
	for (node = deliveries; node; node = node->next)
		task_cleanup(node->data);
	g_list_free(deliveries);

	g_mutex_lock(&pool_lock);
	pool_shutdown = FALSE;
	g_mutex_unlock(&pool_lock);
}
