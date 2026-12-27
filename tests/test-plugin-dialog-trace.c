#include <glib/gstdio.h>
#include <glib.h>
#include <string.h>

#include "libxmms/work.h"
#include "libxmms/trace.h"

static gchar *slow_trace_path;

typedef struct
{
	gint ran;
} TaskMarker;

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

static gboolean wait_for_marker(TaskMarker *marker, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		if (marker_ran(marker))
			return TRUE;
		g_usleep(2000);
	}
	return marker_ran(marker);
}

static void slow_callback_child(gboolean enabled)
{
	const gchar *trace_path = g_getenv("XMMS_TRACE_FILE");
	gchar *contents = NULL;

	g_assert_nonnull(trace_path);
	if (!enabled)
	{
		gint64 started;

		g_assert_false(xmms_trace_enabled());
		started = xmms_work_callback_begin("plugin.callback.disabled");
		g_usleep(20000);
		xmms_work_callback_end("plugin.callback.disabled", started);
		gboolean exists = g_file_test(trace_path,
					      G_FILE_TEST_EXISTS);
		g_assert_false(exists);
		return;
	}
	{
		gint64 started = xmms_work_callback_begin(
			"plugin.callback.slow");
		XmmsWork *work = xmms_work_new(NULL);
		TaskMarker marker = { 0 };

		g_usleep(20000);
		xmms_work_callback_end("plugin.callback.slow", started);
		g_assert_true(xmms_work_submit(work, "dialog.slow-task",
			marker_run, &marker, NULL, NULL, NULL, NULL, NULL,
			NULL));
		g_assert_true(wait_for_marker(&marker, 2000));
		xmms_work_free(work);
		xmms_work_shutdown_all();
	}
	gboolean read = g_file_get_contents(trace_path, &contents, NULL,
					    NULL);
	g_assert_true(read);
	g_assert_nonnull(strstr(contents,
		"\"stage\":\"plugin.callback.slow.end\""));
	g_assert_nonnull(strstr(contents, "stall=investigate"));
	g_assert_nonnull(strstr(contents,
		"\"stage\":\"dialog.slow-task.end\""));
	g_free(contents);
}

static void test_slow_callback_trace_enabled(void)
{
	if (g_test_subprocess())
	{
		slow_callback_child(TRUE);
		return;
	}
	g_remove(slow_trace_path);
	g_setenv("XMMS_TRACE", "1", TRUE);
	g_setenv("XMMS_TRACE_FILE", slow_trace_path, TRUE);
	g_setenv("XMMS_TRACE_CORRELATION", "plugin-dialog", TRUE);
	g_test_trap_subprocess(NULL, 0, 0);
	g_test_trap_assert_passed();
}

static void test_slow_callback_trace_disabled(void)
{
	if (g_test_subprocess())
	{
		slow_callback_child(FALSE);
		return;
	}
	g_remove(slow_trace_path);
	g_setenv("XMMS_TRACE_FILE", slow_trace_path, TRUE);
	g_unsetenv("XMMS_TRACE");
	g_unsetenv("XMMS_TRACE_CORRELATION");
	g_test_trap_subprocess(NULL, 0, 0);
	g_test_trap_assert_passed();
}


void register_plugin_dialog_trace_tests(const gchar *trace_path)
{
	slow_trace_path = g_strdup(trace_path);
	g_test_add_func("/plugin-dialog/slow-callback-trace-enabled",
			test_slow_callback_trace_enabled);
	g_test_add_func("/plugin-dialog/slow-callback-trace-disabled",
			test_slow_callback_trace_disabled);
}
