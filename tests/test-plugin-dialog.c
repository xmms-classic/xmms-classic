/*  XMMS - Cross-platform multimedia player
 *
 *  Focused checks for the shared plugin-dialog work limits, cancellation,
 *  teardown and opt-in slow callback diagnostics.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <string.h>

#include "libxmms/work.h"
#include "libxmms/trace.h"

typedef struct
{
	GMutex lock;
	GCond cond;
	gboolean entered;
	gboolean release;
	gboolean cancelled;
	gboolean finished;
	gboolean worker;
	gint result;
	gint *freed;
	gboolean return_late;
	GThread *main_thread;
}
DelayedProbe;

typedef struct
{
	GThread *main_thread;
	gboolean called;
	gboolean on_main;
	gint result;
}
ProbeDone;

typedef struct
{
	gint value;
	gint *freed;
}
LateResult;

static gpointer delayed_run(gpointer data, GCancellable *cancel)
{
	DelayedProbe *probe = data;

	g_mutex_lock(&probe->lock);
	probe->entered = TRUE;
	probe->worker = g_thread_self() != probe->main_thread;
	g_cond_broadcast(&probe->cond);
	while (!probe->release && !g_cancellable_is_cancelled(cancel))
		g_cond_wait_until(&probe->cond, &probe->lock,
				  g_get_monotonic_time() + 5000);
	probe->cancelled = g_cancellable_is_cancelled(cancel);
	probe->finished = TRUE;
	g_cond_broadcast(&probe->cond);
	g_mutex_unlock(&probe->lock);
	if (probe->return_late)
	{
		LateResult *late = g_new0(LateResult, 1);

		late->value = 99;
		late->freed = probe->freed;
		return late;
	}
	return GINT_TO_POINTER(probe->result);
}

static void delayed_done(gpointer result, gpointer data)
{
	ProbeDone *done = data;

	done->called = TRUE;
	done->on_main = g_thread_self() == done->main_thread;
	done->result = GPOINTER_TO_INT(result);
}

static void late_result_free(gpointer result)
{
	LateResult *late = result;

	if (late)
	{
		if (late->freed)
			(*late->freed)++;
		g_free(late);
	}
}

static void probe_init(DelayedProbe *probe, gint result)
{
	memset(probe, 0, sizeof (*probe));
	g_mutex_init(&probe->lock);
	g_cond_init(&probe->cond);
	probe->result = result;
	probe->main_thread = g_thread_self();
}

static void probe_clear(DelayedProbe *probe)
{
	g_mutex_clear(&probe->lock);
	g_cond_clear(&probe->cond);
}

static void probe_set(DelayedProbe *probe, gboolean *value, gboolean set)
{
	g_mutex_lock(&probe->lock);
	*value = set;
	g_cond_broadcast(&probe->cond);
	g_mutex_unlock(&probe->lock);
}

static gboolean probe_wait(DelayedProbe *probe, gboolean *value,
			   gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;
	gboolean reached = FALSE;

	g_mutex_lock(&probe->lock);
	while (!*value)
		if (!g_cond_wait_until(&probe->cond, &probe->lock, deadline))
			break;
	reached = *value;
	g_mutex_unlock(&probe->lock);
	return reached;
}

static void pump_main(guint iterations)
{
	for (guint i = 0; i < iterations; i++)
		g_main_context_iteration(NULL, FALSE);
}

static gboolean wait_for(gboolean (*predicate)(gpointer), gpointer data,
			 gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (g_get_monotonic_time() < deadline)
	{
		pump_main(8);
		if (predicate(data))
			return TRUE;
		g_usleep(2000);
	}
	return predicate(data);
}

static gboolean done_called(gpointer data)
{
	return ((ProbeDone *) data)->called;
}

typedef struct
{
	gboolean ran;
	gboolean on_main;
	GThread *main_thread;
}
InputMarker;

static gboolean input_marker_cb(gpointer data)
{
	InputMarker *marker = data;

	marker->ran = TRUE;
	marker->on_main = g_thread_self() == marker->main_thread;
	return G_SOURCE_REMOVE;
}

static gpointer quick_run(gpointer data, GCancellable *cancel)
{
	(void) data;
	(void) cancel;
	return NULL;
}

static void test_delayed_probes_keep_input(void)
{
	DelayedProbe device, file;
	ProbeDone device_done = { g_thread_self(), FALSE, FALSE, 0 };
	ProbeDone file_done = { g_thread_self(), FALSE, FALSE, 0 };
	XmmsWork *work = xmms_work_new(NULL);
	InputMarker marker = { FALSE, FALSE, g_thread_self() };
	GSource *source;

	probe_init(&device, 11);
	probe_init(&file, 22);
	gboolean submitted = xmms_work_submit(work, "dialog.device-probe",
		delayed_run, &device, NULL, NULL, delayed_done,
		&device_done, NULL, NULL);
	g_assert_true(submitted);
	submitted = xmms_work_submit(work, "dialog.file-probe",
		delayed_run, &file, NULL, NULL, delayed_done,
		&file_done, NULL, NULL);
	g_assert_true(submitted);
	g_assert_true(probe_wait(&device, &device.entered, 2000));
	g_assert_true(probe_wait(&file, &file.entered, 2000));
	g_assert_cmpuint(xmms_work_active(work), ==, 2);
	g_assert_cmpuint(xmms_work_queued(work), ==, 0);
	g_mutex_lock(&device.lock);
	g_assert_true(device.worker);
	g_mutex_unlock(&device.lock);
	g_mutex_lock(&file.lock);
	g_assert_true(file.worker);
	g_mutex_unlock(&file.lock);

	source = g_idle_source_new();
	g_source_set_priority(source, G_PRIORITY_DEFAULT);
	g_source_set_callback(source, input_marker_cb, &marker, NULL);
	g_source_attach(source, NULL);
	g_source_unref(source);
	pump_main(4);
	g_assert_true(marker.ran);
	g_assert_true(marker.on_main);
	g_assert_false(device_done.called);
	g_assert_false(file_done.called);

	probe_set(&device, &device.release, TRUE);
	g_assert_true(wait_for(done_called, &device_done, 2000));
	g_assert_true(device_done.on_main);
	g_assert_cmpint(device_done.result, ==, 11);
	g_assert_false(file_done.called);

	probe_set(&file, &file.release, TRUE);
	g_assert_true(wait_for(done_called, &file_done, 2000));
	g_assert_true(file_done.on_main);
	g_assert_cmpint(file_done.result, ==, 22);
	probe_clear(&device);
	probe_clear(&file);
	xmms_work_free(work);
	xmms_work_shutdown_all();
}

typedef struct
{
	gint ran;
}
TaskMarker;

static gpointer marker_run(gpointer data, GCancellable *cancel)
{
	TaskMarker *marker = data;

	(void) cancel;
	g_atomic_int_set(&marker->ran, TRUE);
	return NULL;
}

static gboolean marker_ran(gpointer data)
{
	return g_atomic_int_get(&((TaskMarker *) data)->ran) != 0;
}

static void test_bounded_queue_rejects_overflow(void)
{
	DelayedProbe first, second;
	TaskMarker *markers;
	XmmsWork *work = xmms_work_new(NULL);
	guint i;

	probe_init(&first, 1);
	probe_init(&second, 2);
	gboolean submitted = xmms_work_submit(work, "dialog.block-a",
		delayed_run, &first, NULL, NULL, NULL, NULL, NULL, NULL);
	g_assert_true(submitted);
	submitted = xmms_work_submit(work, "dialog.block-b",
		delayed_run, &second, NULL, NULL, NULL, NULL, NULL, NULL);
	g_assert_true(submitted);
	g_assert_true(probe_wait(&first, &first.entered, 2000));
	g_assert_true(probe_wait(&second, &second.entered, 2000));
	markers = g_new0(TaskMarker, XMMS_WORK_MAX_QUEUED + 1);
	for (i = 0; i < XMMS_WORK_MAX_QUEUED; i++)
	{
		gboolean accepted = xmms_work_submit(work, "dialog.queued",
			marker_run, &markers[i], NULL, NULL, NULL, NULL,
			NULL, NULL);
		g_assert_true(accepted);
	}
	g_assert_cmpuint(xmms_work_queued(work), ==, XMMS_WORK_MAX_QUEUED);
	g_assert_false(xmms_work_submit(work, "dialog.overflow",
		marker_run, &markers[XMMS_WORK_MAX_QUEUED], NULL, NULL,
		NULL, NULL, NULL, NULL));
	for (i = 0; i < XMMS_WORK_MAX_QUEUED; i++)
		g_assert_false(marker_ran(&markers[i]));

	probe_set(&first, &first.release, TRUE);
	probe_set(&second, &second.release, TRUE);
	{
		gint64 deadline = g_get_monotonic_time() +
			2 * G_TIME_SPAN_SECOND;
		gboolean all_ran = FALSE;

		while (!all_ran && g_get_monotonic_time() < deadline)
		{
			all_ran = TRUE;
			for (i = 0; i < XMMS_WORK_MAX_QUEUED; i++)
				all_ran = all_ran &&
					marker_ran(&markers[i]);
			pump_main(8);
			g_usleep(2000);
		}
		g_assert_true(all_ran);
	}
	g_assert_cmpuint(xmms_work_active(work), ==, 0);
	g_assert_cmpuint(xmms_work_queued(work), ==, 0);
	{
		gboolean accepted = xmms_work_submit(work,
			"dialog.after-release", marker_run,
			&markers[XMMS_WORK_MAX_QUEUED], NULL, NULL, NULL,
			NULL, NULL, NULL);
		g_assert_true(accepted);
	}
	g_assert_true(wait_for(marker_ran,
		&markers[XMMS_WORK_MAX_QUEUED], 2000));
	probe_clear(&first);
	probe_clear(&second);
	g_free(markers);
	xmms_work_free(work);
	xmms_work_shutdown_all();
}

typedef struct
{
	XmmsWork *work;
	gboolean destroyed;
}
DialogFixture;

static void dialog_destroyed(GtkWidget *widget, gpointer data)
{
	DialogFixture *fixture = data;

	(void) widget;
	fixture->destroyed = TRUE;
	if (fixture->work)
		xmms_work_close(fixture->work);
}

static void test_close_rejects_pending_and_late(void)
{
	DelayedProbe probe;
	gint frees = 0;
	ProbeDone done = { g_thread_self(), FALSE, FALSE, 0 };
	DialogFixture fixture = { 0 };
	GtkWidget *window = gtk_window_new();

	probe_init(&probe, 5);
	probe.return_late = TRUE;
	probe.freed = &frees;
	fixture.work = xmms_work_new(NULL);
	g_signal_connect(window, "destroy", G_CALLBACK(dialog_destroyed),
			 &fixture);
	xmms_work_track_window(window);
	gboolean submitted = xmms_work_submit(fixture.work,
		"dialog.slow-close", delayed_run, &probe, NULL,
		late_result_free, delayed_done, &done, NULL, NULL);
	g_assert_true(submitted);
	submitted = xmms_work_submit(fixture.work,
		"dialog.queued-close", delayed_run, &probe, NULL, NULL,
		delayed_done, &done, NULL, NULL);
	g_assert_true(submitted);
	g_assert_true(probe_wait(&probe, &probe.entered, 2000));
	gtk_window_destroy(GTK_WINDOW(window));
	g_assert_true(fixture.destroyed);
	g_assert_true(xmms_work_is_closed(fixture.work));
	g_assert_true(probe_wait(&probe, &probe.finished, 2000));
	g_mutex_lock(&probe.lock);
	g_assert_true(probe.cancelled);
	g_mutex_unlock(&probe.lock);
	{
		gint64 deadline = g_get_monotonic_time() +
			2 * G_TIME_SPAN_SECOND;

		while (frees < 1 && g_get_monotonic_time() < deadline)
		{
			pump_main(4);
			g_usleep(2000);
		}
	}
	pump_main(10);
	g_assert_false(done.called);
	g_assert_cmpint(frees, ==, 1);
	probe_clear(&probe);
	xmms_work_free(fixture.work);
	xmms_work_shutdown_all();
}

static void test_unload_shutdown_rejects_callbacks(void)
{
	DelayedProbe probe;
	ProbeDone done = { g_thread_self(), FALSE, FALSE, 0 };
	DialogFixture fixture = { 0 };
	GtkWidget *window = gtk_window_new();
	TaskMarker reused_marker = { 0 };

	probe_init(&probe, 3);
	fixture.work = xmms_work_new(NULL);
	g_signal_connect(window, "destroy", G_CALLBACK(dialog_destroyed),
			 &fixture);
	xmms_work_track_window(window);
	gboolean submitted = xmms_work_submit(fixture.work,
		"dialog.slow-unload", delayed_run, &probe, NULL, NULL,
		delayed_done, &done, NULL, NULL);
	g_assert_true(submitted);
	g_assert_true(probe_wait(&probe, &probe.entered, 2000));
	xmms_work_shutdown_all();
	g_assert_true(fixture.destroyed);
	g_assert_true(xmms_work_is_closed(fixture.work));
	g_mutex_lock(&probe.lock);
	g_assert_true(probe.finished);
	g_assert_true(probe.cancelled);
	g_mutex_unlock(&probe.lock);
	pump_main(10);
	g_assert_false(done.called);
	probe_clear(&probe);
	xmms_work_free(fixture.work);

	{
		XmmsWork *reused = xmms_work_new(NULL);

		gboolean accepted = xmms_work_submit(reused,
			"dialog.reused", marker_run, &reused_marker, NULL,
			NULL, NULL, NULL, NULL, NULL);
		g_assert_true(accepted);
		g_assert_true(wait_for(marker_ran, &reused_marker, 2000));
		xmms_work_free(reused);
	}
	xmms_work_shutdown_all();
}

void register_plugin_dialog_trace_tests(const gchar *trace_path);

int main(int argc, char **argv)
{
	gchar *dir = g_dir_make_tmp("xmms-plugin-dialog-XXXXXX", NULL);
	gchar *slow_trace_path;

	g_assert_nonnull(dir);
	slow_trace_path = g_build_filename(dir, "trace.jsonl", NULL);
	g_setenv("TMPDIR", dir, TRUE);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	gtk_init();
	g_test_add_func("/plugin-dialog/delayed-probes-keep-input",
			test_delayed_probes_keep_input);
	g_test_add_func("/plugin-dialog/bounded-queue-rejects-overflow",
			test_bounded_queue_rejects_overflow);
	g_test_add_func("/plugin-dialog/close-rejects-pending-and-late",
			test_close_rejects_pending_and_late);
	g_test_add_func("/plugin-dialog/unload-shutdown-rejects-callbacks",
			test_unload_shutdown_rejects_callbacks);
	register_plugin_dialog_trace_tests(slow_trace_path);
	g_test_run();
	g_unlink(slow_trace_path);
	g_rmdir(dir);
	g_free(slow_trace_path);
	g_free(dir);
	return 0;
}
