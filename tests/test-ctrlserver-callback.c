#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>
#include "test-ctrlserver-support.h"

static gboolean slow_configure(gpointer data, guint16 category,
			       guint16 index)
{
	(void) data;
	(void) category;
	(void) index;
	g_usleep(20000);
	return TRUE;
}

static gboolean slow_about(gpointer data, guint16 category, guint16 index)
{
	(void) data;
	(void) category;
	(void) index;
	g_usleep(20000);
	return TRUE;
}

static void test_plugin_callback_slow_trace(void)
{
	if (g_test_subprocess())
	{
		XmmsCtrlBackend backend = { 0 };
		XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
		XmmsCtrlPluginRef ref = { XMMS_CTRL_PLUGIN_GENERAL, 0 };
		ServerPktHeader hdr;
		XmmsCtrlStatus status;
		gpointer reply = NULL;
		gchar *contents = NULL;
		const gchar *path = g_getenv("XMMS_TRACE_FILE");
		int sv[2];

		backend.plugin_configure = slow_configure;
		backend.plugin_about = slow_about;
		open_pair(sv);
		send_request(sv[0], CMD_PLUGIN_CONFIGURE, &ref, sizeof (ref));
		g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]),
				==, XMMS_CTRL_SERVE_CLOSE);
		recv_reply(sv[0], &hdr, &reply);
		memcpy(&status, reply, sizeof (status));
		g_assert_cmpuint(status.ok, ==, 1);
		g_free(reply);
		reply = NULL;
		send_request(sv[0], CMD_PLUGIN_ABOUT, &ref, sizeof (ref));
		g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]),
				==, XMMS_CTRL_SERVE_CLOSE);
		recv_reply(sv[0], &hdr, &reply);
		memcpy(&status, reply, sizeof (status));
		g_assert_cmpuint(status.ok, ==, 1);
		g_free(reply);
		close_pair(sv);
		xmms_ctrl_registry_free(registry);
		g_assert_nonnull(path);
		gboolean read = g_file_get_contents(path, &contents, NULL, NULL);
		g_assert_true(read);
		g_assert_nonnull(strstr(contents,
			"\"stage\":\"plugin.configure.end\""));
		g_assert_nonnull(strstr(contents,
			"\"stage\":\"plugin.about.end\""));
		g_assert_nonnull(strstr(contents, "stall=investigate"));
		g_free(contents);
		return;
	}
	{
		gchar *path = g_strdup_printf("%s/xmms-ctrl-trace-%d.jsonl",
					      g_get_tmp_dir(), (int) getpid());

		g_remove(path);
		g_setenv("XMMS_TRACE", "1", TRUE);
		g_setenv("XMMS_TRACE_FILE", path, TRUE);
		g_setenv("XMMS_TRACE_CORRELATION", "ctrlserver", TRUE);
		g_test_trap_subprocess(NULL, 0, 0);
		g_test_trap_assert_passed();
		g_remove(path);
		g_free(path);
	}
}

void register_ctrlserver_callback_tests(void)
{
	g_test_add_func("/ctrlserver/plugin-callback-slow-trace",
			test_plugin_callback_slow_trace);
}
