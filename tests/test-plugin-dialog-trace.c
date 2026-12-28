#include <glib/gstdio.h>
#include <glib.h>
#include <string.h>

#include "libxmms/work.h"
#include "libxmms/trace.h"
#include "work-test-support.h"

static gchar *slow_trace_path;

static void traced_callback(const gchar *stage)
{
	XMMS_TRACE_CALLBACK(stage);
}

static gint64 work_trace_begin(const gchar *stage, gpointer data)
{
	(void) data;
	return xmms_trace_span_begin(stage, NULL);
}

static void work_trace_end(const gchar *stage, gint64 started, gpointer data)
{
	(void) data;
	xmms_trace_span_end(stage, started);
}

static void slow_callback_child(gboolean enabled)
{
	const gchar *trace_path = g_getenv("XMMS_TRACE_FILE");
	gchar *contents = NULL;

	g_assert_nonnull(trace_path);
	if (!enabled)
	{
		g_assert_false(xmms_trace_enabled());
		traced_callback("plugin.callback.disabled");
		gboolean exists = g_file_test(trace_path, G_FILE_TEST_EXISTS);

		g_assert_false(exists);
		return;
	}
	{
		XmmsWork *work = xmms_work_new(NULL);
		XmmsWorkTestMarker marker = { 0 };

		xmms_work_set_trace(work_trace_begin, work_trace_end, NULL);
		traced_callback("plugin.callback.slow");
		xmms_trace_span_begin("plugin.callback.slow-classified",
				      NULL);
		xmms_trace_span_end_waited("plugin.callback.slow-classified",
					   20000);
		g_assert_true(xmms_work_submit(work, "dialog.slow-task",
			xmms_work_test_marker_run, &marker, NULL, NULL, NULL,
			NULL, NULL, NULL));
		g_assert_true(xmms_work_test_marker_wait(&marker, 2000));
		xmms_work_free(work);
		xmms_work_shutdown_all();
		xmms_work_set_trace(NULL, NULL, NULL);
	}
	gboolean read = g_file_get_contents(trace_path, &contents, NULL,
					    NULL);
	g_assert_true(read);
	{
		const gchar *begin = strstr(contents,
			"\"stage\":\"plugin.callback.slow.begin\"");
		const gchar *end = strstr(contents,
			"\"stage\":\"plugin.callback.slow.end\"");
		const gchar *work_begin = strstr(contents,
			"\"stage\":\"dialog.slow-task.begin\"");
		const gchar *work_end = strstr(contents,
			"\"stage\":\"dialog.slow-task.end\"");

		g_assert_nonnull(begin);
		g_assert_nonnull(end);
		g_assert_true(begin < end);
		g_assert_nonnull(work_begin);
		g_assert_nonnull(work_end);
		g_assert_true(work_begin < work_end);
	}
	g_assert_nonnull(strstr(contents,
		"\"stage\":\"plugin.callback.slow-classified.end\""));
	g_assert_nonnull(strstr(contents,
		"waited_us=20000,stall=investigate"));
	g_assert_nonnull(strstr(contents, "stall="));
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
