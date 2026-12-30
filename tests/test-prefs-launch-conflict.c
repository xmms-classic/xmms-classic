#include <X11/Xlib.h>
#include <fcntl.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/xmmsctrl_internal.h"
#include "../libxmms/ctrlproto.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define CONFLICT_WAIT_ATTEMPTS 500
#define CONFLICT_WAIT_DELAY_US 20000

static gchar *conflict_runtime;

static Window conflict_wait_for_window(Display *display, const gchar *title)
{
	return test_wait_for_window_attempts(display, title,
					     CONFLICT_WAIT_ATTEMPTS);
}

static gboolean conflict_wait_for_file_text(const gchar *path,
					    const gchar *needle)
{
	guint attempt;

	for (attempt = 0; attempt < CONFLICT_WAIT_ATTEMPTS; attempt++)
	{
		gchar *contents = NULL;

		if (g_file_get_contents(path, &contents, NULL, NULL))
		{
			gboolean found = strstr(contents, needle) != NULL;

			g_free(contents);
			if (found)
				return TRUE;
		}
		g_usleep(CONFLICT_WAIT_DELAY_US);
	}
	return FALSE;
}

static void conflict_set_config(const gchar *section, const gchar *key,
				const gchar *value)
{
	GByteArray *payload = g_byte_array_new();
	gpointer reply = NULL;
	guint32 length = 0;

	g_byte_array_append(payload, (const guint8 *) section,
			    strlen(section) + 1);
	g_byte_array_append(payload, (const guint8 *) key, strlen(key) + 1);
	g_byte_array_append(payload, (const guint8 *) value,
			    strlen(value) + 1);
	g_assert_true(xmms_ctrl_client_request(0, CMD_CONFIG_SET,
					       payload->data, payload->len,
					       &reply, &length));
	g_assert_nonnull(reply);
	g_assert_cmpuint(length, ==, sizeof (XmmsCtrlStatus));
	g_assert_cmpuint(((XmmsCtrlStatus *) reply)->ok, ==, 1);
	g_free(reply);
	g_byte_array_free(payload, TRUE);
}

static void test_conflict_merge_is_quiet(void)
{
	gchar *profile = g_build_filename(conflict_runtime, "conflict-merge",
					  NULL);
	gchar *config_path = g_build_filename(profile, "config", NULL);
	gchar *journal_path = g_strconcat(config_path, ".sync", NULL);
	gchar *log_path = g_build_filename(conflict_runtime,
					   "xmms-conflict.log", NULL);
	gchar *display_name = NULL;
	gchar *contents = NULL;
	Display *display;
	GPid xvfb = 0;
	GPid core = 0;
	const gchar *core_arguments[] = { XMMS_BINARY, NULL };
	const gchar *config =
		"[xmms]\n"
		"equalizer_gain_format=db-v1\n"
		"equalizer_preamp=0\n"
		"playlist_visible=FALSE\n"
		"equalizer_visible=FALSE\n"
		"dim_titlebar=FALSE\n"
		"snap_distance=10\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n";
	const gchar *external =
		"[xmms]\n"
		"equalizer_gain_format=db-v1\n"
		"playlist_visible=FALSE\n"
		"equalizer_visible=FALSE\n"
		"dim_titlebar=FALSE\n"
		"snap_distance=25\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n";
	const gchar *external_journal = "[xmms]\nsnap_distance=25\n";
	Window window;
	guint attempt;
	gboolean pinged = FALSE;
	gint lock_fd;
	gboolean written;

	g_assert_cmpint(g_mkdir_with_parents(profile, 0700), ==, 0);
	g_setenv("XMMS_USER_DIR", profile, TRUE);
	written = g_file_set_contents(config_path, config, -1, NULL);
	g_assert_true(written);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_spawn_on_display(display_name, core_arguments, NULL, NULL, NULL,
			      NULL, log_path, &core);
	window = conflict_wait_for_window(display, "XMMS");
	g_assert_cmpuint(window, !=, None);
	for (attempt = 0; attempt < CONFLICT_WAIT_ATTEMPTS && !pinged; attempt++)
	{
		pinged = xmms_remote_get_version(0) > 0;
		if (!pinged)
			g_usleep(CONFLICT_WAIT_DELAY_US);
	}
	g_assert_true(pinged);
	g_usleep(300000);

	lock_fd = open(profile, O_RDONLY | O_CLOEXEC);
	g_assert_cmpint(lock_fd, >=, 0);
	{
		gint locked = flock(lock_fd, LOCK_EX);

		g_assert_cmpint(locked, ==, 0);
	}
	conflict_set_config("xmms", "snap_distance", "40");
	g_usleep(300000);
	written = g_file_set_contents(config_path, external, -1, NULL);
	g_assert_true(written);
	written = g_file_set_contents(journal_path, external_journal, -1, NULL);
	g_assert_true(written);
	close(lock_fd);
	g_assert_true(conflict_wait_for_file_text(journal_path, "dim_titlebar=FALSE"));
	g_usleep(300000);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Configuration conflict"),
			 ==, None);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Unable to save configuration"),
			 ==, None);
	written = g_file_get_contents(log_path, &contents, NULL, NULL);
	g_assert_true(written);
	g_assert_null(strstr(contents, "Shared setting conflict"));
	g_assert_null(strstr(contents, "Configuration conflict"));
	g_free(contents);

	test_terminate_child(core);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	g_unsetenv("XMMS_USER_DIR");
	test_remove_tree(profile);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
	g_free(journal_path);
	g_free(config_path);
	g_free(profile);
}

void register_prefs_conflict_launch_tests(const gchar *runtime_directory)
{
	conflict_runtime = g_strdup(runtime_directory);
	g_test_add_func("/prefslaunch/conflict-merge-quiet",
			test_conflict_merge_is_quiet);
}
