#include <glib.h>
#include <gtk/gtk.h>
#include <string.h>

#include "Input/file-info.h"
#include "libxmms/work.h"

typedef struct
{
	gboolean called;
	gboolean on_main;
	gint value;
	GThread *main_thread;
}
ApplyState;

typedef struct
{
	GMutex lock;
	GCond cond;
	gboolean entered;
	gboolean release;
	gboolean cancelled;
	gboolean finished;
	gboolean worker;
	GThread *main_thread;
	gint value;
	gint freed;
	ApplyState *apply;
}
DelayedProbe;

typedef struct
{
	gint value;
	gint *freed;
	ApplyState *apply;
}
ProbeResult;

static gpointer delayed_probe_run(gpointer data, GCancellable *cancel)
{
	DelayedProbe *probe = data;
	ProbeResult *result;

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
	result = g_new0(ProbeResult, 1);
	result->value = probe->value;
	result->freed = &probe->freed;
	result->apply = probe->apply;
	return result;
}

static void apply_probe_result(gpointer data, CodecFileInfo *info)
{
	ProbeResult *result = data;

	if (!result || !result->apply)
		return;
	result->apply->called = TRUE;
	result->apply->on_main = g_thread_self() ==
		result->apply->main_thread;
	result->apply->value = result->value;
	*info = (CodecFileInfo) {
		.duration_ms = result->value,
		.bitrate_bps = 128000,
		.sample_rate = 48000,
		.channels = 2,
	};
}

static void free_probe_result(gpointer data)
{
	ProbeResult *result = data;

	if (!result)
		return;
	if (result->freed)
		g_atomic_int_inc(result->freed);
	g_free(result);
}

static void probe_init(DelayedProbe *probe)
{
	memset(probe, 0, sizeof (*probe));
	g_mutex_init(&probe->lock);
	g_cond_init(&probe->cond);
	probe->main_thread = g_thread_self();
}

static void probe_clear(DelayedProbe *probe)
{
	g_mutex_clear(&probe->lock);
	g_cond_clear(&probe->cond);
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

static void probe_release(DelayedProbe *probe)
{
	g_mutex_lock(&probe->lock);
	probe->release = TRUE;
	g_cond_broadcast(&probe->cond);
	g_mutex_unlock(&probe->lock);
}

static GtkWidget *find_info_window(void)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *dialog = NULL;

	for (GList *node = windows; node; node = node->next)
		if (g_strcmp0(gtk_widget_get_name(GTK_WIDGET(node->data)),
			      "file-info") == 0)
		{
			dialog = GTK_WIDGET(node->data);
			break;
		}
	g_list_free(windows);
	return dialog;
}

static GtkWidget *find_named(GtkWidget *root, const char *name)
{
	GtkWidget *child;

	if (g_strcmp0(gtk_widget_get_name(root), name) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_named(child, name);

		if (found)
			return found;
	}
	return NULL;
}

static const gchar *info_field(GtkWidget *dialog, const char *name)
{
	GtkWidget *field = find_named(dialog, name);

	g_assert_nonnull(field);
	g_assert_true(GTK_IS_LABEL(field));
	return gtk_label_get_text(GTK_LABEL(field));
}

static gboolean wait_until(gboolean (*predicate)(gpointer), gpointer data,
			   gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		if (predicate(data))
			return TRUE;
		g_usleep(1000);
	}
	return predicate(data);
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

static gboolean apply_called(gpointer data)
{
	return ((ApplyState *) data)->called;
}

static gboolean freed_ready(gpointer data)
{
	return g_atomic_int_get((gint *) data) >= 1;
}

static void test_delayed_probe_updates_on_main_context(void)
{
	DelayedProbe probe;
	ApplyState apply = { FALSE, FALSE, 0, g_thread_self() };
	const CodecFileInfo pending = { .duration_ms = -1,
		.bitrate_bps = -1 };
	GtkWidget *dialog;
	InputMarker marker = { FALSE, FALSE, g_thread_self() };
	GSource *source;

	probe_init(&probe);
	probe.value = 3000;
	probe.apply = &apply;
	codec_file_info_box_async("delayed.flac", delayed_probe_run, &probe,
				  NULL, apply_probe_result, free_probe_result,
				  &pending);
	g_assert_true(probe_wait(&probe, &probe.entered, 2000));
	g_mutex_lock(&probe.lock);
	g_assert_true(probe.worker);
	g_mutex_unlock(&probe.lock);
	dialog = find_info_window();
	g_assert_nonnull(dialog);
	gpointer busy = g_object_get_data(G_OBJECT(dialog), "file-info-busy");

	g_assert_nonnull(busy);
	g_assert_cmpstr(info_field(dialog, "file-info-duration"), ==, "N/A");
	g_assert_cmpstr(info_field(dialog, "file-info-bitrate"), ==, "N/A");
	g_assert_false(apply.called);

	source = g_idle_source_new();
	g_source_set_priority(source, G_PRIORITY_DEFAULT);
	g_source_set_callback(source, input_marker_cb, &marker, NULL);
	g_source_attach(source, NULL);
	g_source_unref(source);
	while (g_main_context_iteration(NULL, FALSE))
		;
	g_assert_true(marker.ran);
	g_assert_true(marker.on_main);
	g_assert_false(apply.called);
	g_assert_true(probe_wait(&probe, &probe.entered, 2000));

	probe_release(&probe);
	g_assert_true(wait_until(apply_called, &apply, 2000));
	g_assert_true(apply.on_main);
	g_assert_cmpint(apply.value, ==, 3000);
	g_assert_cmpstr(info_field(dialog, "file-info-duration"), ==,
			"0:03");
	g_assert_cmpstr(info_field(dialog, "file-info-bitrate"), ==,
			"128 kbps");
	g_assert_cmpstr(info_field(dialog, "file-info-rate"), ==,
			"48000 Hz");
	g_assert_cmpstr(info_field(dialog, "file-info-channels"), ==,
			"Stereo");
	busy = g_object_get_data(G_OBJECT(dialog), "file-info-busy");
	g_assert_null(busy);
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(find_info_window());
	probe_clear(&probe);
}

static void test_close_rejects_late_result(void)
{
	DelayedProbe probe;
	ApplyState apply = { FALSE, FALSE, 0, g_thread_self() };
	const CodecFileInfo pending = { .duration_ms = -1,
		.bitrate_bps = -1 };
	GtkWidget *dialog;

	probe_init(&probe);
	probe.value = 5000;
	probe.apply = &apply;
	codec_file_info_box_async("closed.flac", delayed_probe_run, &probe,
				  NULL, apply_probe_result, free_probe_result,
				  &pending);
	g_assert_true(probe_wait(&probe, &probe.entered, 2000));
	dialog = find_info_window();
	g_assert_nonnull(dialog);
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(find_info_window());
	probe_release(&probe);
	g_assert_true(probe_wait(&probe, &probe.finished, 2000));
	g_assert_true(wait_until(freed_ready, &probe.freed, 2000));
	while (g_main_context_iteration(NULL, FALSE))
		;
	g_assert_false(apply.called);
	gint freed = g_atomic_int_get(&probe.freed);

	g_assert_cmpint(freed, ==, 1);
	g_assert_null(find_info_window());
	xmms_work_shutdown_all();
	probe_clear(&probe);
}

static void test_unload_rejects_late_result(void)
{
	DelayedProbe probe;
	ApplyState apply = { FALSE, FALSE, 0, g_thread_self() };
	const CodecFileInfo pending = { .duration_ms = -1,
		.bitrate_bps = -1 };

	probe_init(&probe);
	probe.value = 7000;
	probe.apply = &apply;
	codec_file_info_box_async("unloaded.flac", delayed_probe_run, &probe,
				  NULL, apply_probe_result, free_probe_result,
				  &pending);
	g_assert_true(probe_wait(&probe, &probe.entered, 2000));
	g_assert_nonnull(find_info_window());
	xmms_work_shutdown_all();
	g_assert_null(find_info_window());
	g_mutex_lock(&probe.lock);
	g_assert_true(probe.finished);
	g_assert_true(probe.cancelled);
	g_mutex_unlock(&probe.lock);
	gint freed = g_atomic_int_get(&probe.freed);

	g_assert_cmpint(freed, ==, 1);
	while (g_main_context_iteration(NULL, FALSE))
		;
	g_assert_false(apply.called);
	g_assert_null(find_info_window());
	probe_clear(&probe);
}

typedef struct
{
	XmmsWork *work;
	gboolean called;
	gboolean on_main;
	GThread *main_thread;
}
FreeOnDone;

static gpointer quick_work_run(gpointer data, GCancellable *cancel)
{
	(void) data;
	(void) cancel;
	return GINT_TO_POINTER(7);
}

static void free_work_done(gpointer result, gpointer data)
{
	FreeOnDone *state = data;
	XmmsWork *work;

	(void) result;
	state->called = TRUE;
	state->on_main = g_thread_self() == state->main_thread;
	work = state->work;
	state->work = NULL;
	xmms_work_free(work);
}

static gboolean free_done_called(gpointer data)
{
	return ((FreeOnDone *) data)->called;
}

static void test_done_can_free_work(void)
{
	for (guint i = 0; i < 200; i++)
	{
		FreeOnDone state = { xmms_work_new(NULL), FALSE, FALSE,
			g_thread_self() };

		g_assert_true(xmms_work_submit(state.work,
			"dialog.free-in-done", quick_work_run, NULL, NULL,
			NULL, free_work_done, &state, NULL, NULL));
		g_assert_true(wait_until(free_done_called, &state, 2000));
		g_assert_true(state.on_main);
	}
	xmms_work_shutdown_all();
}

int main(int argc, char **argv)
{
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	g_test_init(&argc, &argv, NULL);
	gtk_init();
	g_test_add_func("/file-info-async/delayed-probe-main-context",
			test_delayed_probe_updates_on_main_context);
	g_test_add_func("/file-info-async/close-rejects-late-result",
			test_close_rejects_late_result);
	g_test_add_func("/file-info-async/unload-rejects-late-result",
			test_unload_rejects_late_result);
	g_test_add_func("/file-info-async/done-frees-work",
			test_done_can_free_work);
	return g_test_run();
}
