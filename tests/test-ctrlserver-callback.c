#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>
#include "test-ctrlserver-support.h"

static gboolean slow_configure(gpointer data, guint16 category,
			       const gchar *identity)
{
	(void) data;
	(void) category;
	(void) identity;
	return TRUE;
}

static gboolean slow_about(gpointer data, guint16 category,
			   const gchar *identity)
{
	(void) data;
	(void) category;
	(void) identity;
	return TRUE;
}

static void run_plugin_callbacks(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	XmmsCtrlPluginRef ref = { XMMS_CTRL_PLUGIN_GENERAL, 0 };
	ServerPktHeader hdr;
	XmmsCtrlStatus status;
	gpointer reply = NULL;
	int sv[2];

	fake_add_plugin(&fake, 0, XMMS_CTRL_PLUGIN_GENERAL, 0,
			"general.so", "General   [general.so]");
	backend = fake_backend(&fake);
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
	g_ptr_array_unref(fake.plugins);
}

static void test_plugin_callback_slow_trace(void)
{
	if (g_test_subprocess())
	{
		gchar *contents = NULL;
		const gchar *path = g_getenv("XMMS_TRACE_FILE");
		const gchar *configure_begin;
		const gchar *configure_end;
		const gchar *about_begin;
		const gchar *about_end;

		run_plugin_callbacks();
		g_assert_nonnull(path);
		gboolean read = g_file_get_contents(path, &contents, NULL, NULL);

		g_assert_true(read);
		configure_begin = strstr(contents,
			"\"stage\":\"plugin.configure.begin\"");
		configure_end = strstr(contents,
			"\"stage\":\"plugin.configure.end\"");
		about_begin = strstr(contents,
			"\"stage\":\"plugin.about.begin\"");
		about_end = strstr(contents,
			"\"stage\":\"plugin.about.end\"");
		g_assert_nonnull(configure_begin);
		g_assert_nonnull(configure_end);
		g_assert_nonnull(about_begin);
		g_assert_nonnull(about_end);
		g_assert_true(configure_begin < configure_end);
		g_assert_true(configure_end < about_begin);
		g_assert_true(about_begin < about_end);
		g_assert_nonnull(strstr(contents, "stall="));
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

static void test_plugin_callback_trace_disabled(void)
{
	if (g_test_subprocess())
	{
		const gchar *path = g_getenv("XMMS_TRACE_FILE");

		run_plugin_callbacks();
		g_assert_nonnull(path);
		gboolean exists = g_file_test(path, G_FILE_TEST_EXISTS);

		g_assert_false(exists);
		return;
	}
	{
		gchar *path = g_strdup_printf("%s/xmms-ctrl-trace-off-%d.jsonl",
					      g_get_tmp_dir(), (int) getpid());

		g_remove(path);
		g_setenv("XMMS_TRACE_FILE", path, TRUE);
		g_unsetenv("XMMS_TRACE");
		g_unsetenv("XMMS_TRACE_CORRELATION");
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
	g_test_add_func("/ctrlserver/plugin-callback-trace-disabled",
			test_plugin_callback_trace_disabled);
}
