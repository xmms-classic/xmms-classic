/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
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

#include <glib.h>
#include <glib/gstdio.h>
#include <sys/wait.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "../libxmms/configfile.h"
#include "../libxmms/xmmsctrl.h"
#include "../xmms/cvr_default.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

static Display *open_test_display(void)
{
	Display *display = XOpenDisplay(g_getenv("DISPLAY"));

	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	return display;
}

static void write_seeded_config(const gchar *user_dir, const gchar *contents)
{
	gchar *path = g_build_filename(user_dir, "config", NULL);
	gboolean written;
	gint made = g_mkdir_with_parents(user_dir, 0700);

	g_assert_cmpint(made, ==, 0);
	written = g_file_set_contents(path, contents, -1, NULL);
	g_assert_true(written);
	g_free(path);
}

static ConfigFile *open_config(const gchar *user_dir)
{
	gchar *path = g_build_filename(user_dir, "config", NULL);
	ConfigFile *file = xmms_cfg_open_file(path);

	g_assert_nonnull(file);
	g_free(path);
	return file;
}

static void save_open_config(ConfigFile *file, const gchar *user_dir)
{
	gchar *path = g_build_filename(user_dir, "config", NULL);

	g_assert_true(xmms_cfg_write_file(file, path));
	g_free(path);
}

static gboolean file_marker(const gchar *user_dir, gboolean *present)
{
	ConfigFile *file = open_config(user_dir);
	gboolean value = FALSE;

	*present = xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
					 CVR_DEFAULT_MARKER_KEY, &value);
	xmms_cfg_free(file);
	return value;
}

static gboolean wait_for_marker(const gchar *user_dir)
{
	guint i;

	for (i = 0; i < 80; i++)
	{
		gboolean present = FALSE;
		gboolean value = file_marker(user_dir, &present);

		if (present && value)
			return TRUE;
		g_usleep(25000);
	}
	return FALSE;
}

static gchar *file_gplugins(const gchar *user_dir)
{
	ConfigFile *file = open_config(user_dir);
	gchar *list = NULL;

	xmms_cfg_read_string(file, "xmms", "enabled_gplugins", &list);
	xmms_cfg_free(file);
	return list;
}

static void remove_gplugins_key(const gchar *user_dir)
{
	ConfigFile *file = open_config(user_dir);

	xmms_cfg_remove_key(file, "xmms", "enabled_gplugins");
	save_open_config(file, user_dir);
	xmms_cfg_free(file);
}

static void assert_no_online_fetch_key(const gchar *user_dir)
{
	ConfigFile *file = open_config(user_dir);
	gboolean online = TRUE;
	gboolean present = xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
						 "lyrics_online_fetch",
						 &online);

	g_assert_false(present && online);
	xmms_cfg_free(file);
}

static GPid spawn_player(const gchar *home, const gchar *user_dir)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar **environment;
	GPid child = 0;

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11", TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo", TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	if (user_dir)
		environment = g_environ_setenv(environment, "XMMS_USER_DIR",
					       user_dir, TRUE);
	else
		environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");

	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

static void quit_cleanly(GPid child)
{
	gint status = 0;
	gboolean exited = FALSE;
	gboolean running, normal_exit;
	gint exit_code;
	guint i;

	running = xmms_remote_is_running(0);
	g_assert_true(running);
	xmms_remote_quit(0);
	for (i = 0; i < 500; i++)
	{
		if (waitpid(child, &status, WNOHANG) == child)
		{
			exited = TRUE;
			break;
		}
		g_usleep(20000);
	}
	if (!exited)
		test_terminate_child_attempts(child, 100, 20000);
	g_spawn_close_pid(child);
	g_assert_true(exited);
	normal_exit = WIFEXITED(status);
	exit_code = normal_exit ? WEXITSTATUS(status) : -1;
	g_assert_true(normal_exit);
	g_assert_cmpint(exit_code, ==, 0);
}

static Window wait_window(Display *display, const gchar *title)
{
	return test_wait_for_window_attempts(display, title, 200);
}

static gboolean cvr_window_absent(Display *display, guint settle_ms)
{
	guint i;
	for (i = 0; i < settle_ms / 25; i++)
	{
		if (test_find_mapped_window(display, DefaultRootWindow(display),
					    "CoverViewerXP") != None)
			return FALSE;
		g_usleep(25000);
	}
	return TRUE;
}

static void test_fresh_custom_user_dir_enables_cvr(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-fresh-XXXXXX", NULL);
	gchar *home = g_build_filename(root, "home", NULL);
	gchar *user_dir = g_build_filename(root, "snap-common", ".xmms", NULL);
	Display *display = open_test_display();
	gchar *list;
	gboolean present = FALSE, value;
	Window cvr;
	GPid child;

	g_assert_nonnull(display);
	g_assert_cmpint(g_mkdir_with_parents(home, 0700), ==, 0);
	child = spawn_player(home, user_dir);

	g_assert_cmpuint(wait_window(display, "XMMS"), !=, None);
	cvr = wait_window(display, "CoverViewerXP");
	g_assert_cmpuint(cvr, !=, None);

	quit_cleanly(child);
	g_assert_true(wait_for_marker(user_dir));
	value = file_marker(user_dir, &present);
	g_assert_true(present && value);
	list = file_gplugins(user_dir);
	g_assert_nonnull(list);
	g_assert_true(cvr_default_plugin_listed(list));
	g_free(list);
	assert_no_online_fetch_key(user_dir);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(home);
	g_free(user_dir);

}

static void test_upgrade_prior_closer_once_and_no_resurrection(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-upgrade-XXXXXX", NULL);
	gchar *home = g_build_filename(root, "home", NULL);
	gchar *user_dir = g_build_filename(home, ".xmms", NULL);
	Display *display = open_test_display();
	gchar *list;
	gboolean present = FALSE, value;
	GPid child;

	g_assert_nonnull(display);
	g_assert_cmpint(g_mkdir_with_parents(home, 0700), ==, 0);
	write_seeded_config(user_dir,
			    "[xmms]\nplayer_x=33\nplayer_y=44\n"
			    "[coverviewerxp]\nwindow_x=500\nwindow_y=300\n");
	child = spawn_player(home, NULL);

	g_assert_cmpuint(wait_window(display, "XMMS"), !=, None);
	g_assert_cmpuint(wait_window(display, "CoverViewerXP"), !=, None);

	g_assert_true(wait_for_marker(user_dir));
	value = file_marker(user_dir, &present);
	g_assert_true(present && value);
	list = file_gplugins(user_dir);
	g_assert_nonnull(list);
	g_assert_true(cvr_default_plugin_listed(list));
	g_free(list);

	quit_cleanly(child);
	value = file_marker(user_dir, &present);
	g_assert_true(present && value);
	list = file_gplugins(user_dir);
	g_assert_nonnull(list);
	g_assert_true(cvr_default_plugin_listed(list));
	g_free(list);
	assert_no_online_fetch_key(user_dir);

	remove_gplugins_key(user_dir);
	child = spawn_player(home, NULL);
	g_assert_cmpuint(wait_window(display, "XMMS"), !=, None);
	g_assert_true(cvr_window_absent(display, 1500));
	quit_cleanly(child);

	value = file_marker(user_dir, &present);
	g_assert_true(present && value);
	list = file_gplugins(user_dir);
	g_assert_null(list);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(home);
	g_free(user_dir);

}

static void test_already_enabled_preserves_size_and_enables_list(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-already-XXXXXX", NULL);
	gchar *home = g_build_filename(root, "home", NULL);
	gchar *user_dir = g_build_filename(root, "user-profile", NULL);
	Display *display = open_test_display();
	ConfigFile *file;
	gchar *list;
	gboolean present = FALSE, value;
	gint width = 0, height = 0;
	GPid child;

	g_assert_nonnull(display);
	g_assert_cmpint(g_mkdir_with_parents(home, 0700), ==, 0);
	write_seeded_config(user_dir,
			    "[xmms]\nenabled_gplugins=libcoverviewerxp.so\n"
			    "[coverviewerxp]\nwindow_width=400\n"
			    "window_height=300\n");
	child = spawn_player(home, user_dir);

	g_assert_cmpuint(wait_window(display, "CoverViewerXP"), !=, None);
	g_assert_true(wait_for_marker(user_dir));
	value = file_marker(user_dir, &present);
	g_assert_true(present && value);
	quit_cleanly(child);

	value = file_marker(user_dir, &present);
	g_assert_true(present && value);
	list = file_gplugins(user_dir);
	g_assert_cmpstr(list, ==, "libcoverviewerxp.so");
	g_free(list);

	file = open_config(user_dir);
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION,
					"window_width", &width));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION,
					"window_height", &height));
	xmms_cfg_free(file);
	g_assert_cmpint(width, ==, 400);
	g_assert_cmpint(height, ==, 300);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(home);
	g_free(user_dir);

}

static void test_separate_directories_migrate_independently(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-indep-XXXXXX", NULL);
	gchar *home = g_build_filename(root, "home", NULL);
	gchar *user_a = g_build_filename(root, "profile-a", NULL);
	gchar *user_b = g_build_filename(home, ".xmms", NULL);
	Display *display = open_test_display();
	gboolean present = FALSE, value;
	GPid child;

	g_assert_nonnull(display);
	g_assert_cmpint(g_mkdir_with_parents(home, 0700), ==, 0);
	write_seeded_config(user_a, "[xmms]\nplayer_x=10\n");
	write_seeded_config(user_b, "[xmms]\nplayer_x=20\n");

	child = spawn_player(home, user_a);
	g_assert_cmpuint(wait_window(display, "CoverViewerXP"), !=, None);
	quit_cleanly(child);

	value = file_marker(user_a, &present);
	g_assert_true(present && value);
	present = FALSE;
	value = file_marker(user_b, &present);
	g_assert_false(present);

	child = spawn_player(home, NULL);
	g_assert_cmpuint(wait_window(display, "CoverViewerXP"), !=, None);
	quit_cleanly(child);

	value = file_marker(user_b, &present);
	g_assert_true(present && value);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(home);
	g_free(user_a);
	g_free(user_b);

}

static gboolean wait_cvr_gone(Display *display, guint timeout_ms)
{
	guint i;
	for (i = 0; i < timeout_ms / 25; i++)
	{
		if (test_find_mapped_window(display, DefaultRootWindow(display),
					    "CoverViewerXP") == None)
			return TRUE;
		g_usleep(25000);
	}
	return FALSE;
}

static gboolean saved_cvr_disabled(const gchar *user_dir)
{
	gchar *list = file_gplugins(user_dir);
	gboolean present = FALSE, ok;
	ok = file_marker(user_dir, &present) && present &&
	     !cvr_default_plugin_listed(list);
	g_free(list);
	return ok;
}

static void assert_saved_cvr_disabled(const gchar *user_dir)
{
	g_assert_true(saved_cvr_disabled(user_dir));
}

static gboolean wait_saved_cvr_disabled(const gchar *user_dir)
{
	guint i;
	for (i = 0; i < 200 && !saved_cvr_disabled(user_dir); i++)
		g_usleep(25000);
	return saved_cvr_disabled(user_dir);
}

static void test_live_close_never_resurrects(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-live-close-XXXXXX", NULL);
	gchar *home = g_build_filename(root, "home", NULL);
	gchar *user_dir = g_build_filename(home, ".xmms", NULL);
	Display *display = open_test_display();
	XClientMessageEvent ev;
	Atom protocols, del;
	Window cvr;
	XWindowAttributes attrs;
	GPid player;

	g_assert_cmpint(g_mkdir_with_parents(home, 0700), ==, 0);
	write_seeded_config(user_dir,
		"[xmms]\ndoublesize=FALSE\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nskin_scale=0\nwindow_scale=1\n"
		"playlist_visible=FALSE\nequalizer_visible=FALSE\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
		"window_x=420\nwindow_y=240\nwindow_width=275\nwindow_height=232\n");
	player = spawn_player(home, NULL);
	cvr = wait_window(display, "CoverViewerXP");
	g_assert_cmpuint(cvr, !=, None);
	g_assert_true(XGetWindowAttributes(display, cvr, &attrs));
	g_assert_cmpint(attrs.width, ==, 275);
	g_assert_cmpint(attrs.height, ==, 232);

	protocols = XInternAtom(display, "WM_PROTOCOLS", False);
	del = XInternAtom(display, "WM_DELETE_WINDOW", False);
	ev = (XClientMessageEvent) {
		.type = ClientMessage, .display = display, .window = cvr,
		.message_type = protocols, .format = 32,
		.data.l = { del, CurrentTime }
	};
	XSendEvent(display, cvr, False, NoEventMask, (XEvent *) &ev);
	XSync(display, False);
	g_assert_true(wait_cvr_gone(display, 5000));
	g_assert_true(wait_saved_cvr_disabled(user_dir));
	quit_cleanly(player);
	assert_saved_cvr_disabled(user_dir);

	player = spawn_player(home, NULL);
	g_assert_cmpuint(wait_window(display, "XMMS"), !=, None);
	g_assert_true(cvr_window_absent(display, 1500));
	quit_cleanly(player);
	assert_saved_cvr_disabled(user_dir);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(home);
	g_free(user_dir);
}

int main(int argc, char **argv)
{
	int status;

	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/cvr-default-e2e/fresh-custom-user-dir-enables",
			test_fresh_custom_user_dir_enables_cvr);
	g_test_add_func("/cvr-default-e2e/upgrade-prior-closer-and-no-resurrection",
			test_upgrade_prior_closer_once_and_no_resurrection);
	g_test_add_func("/cvr-default-e2e/already-enabled-preserved",
			test_already_enabled_preserves_size_and_enables_list);
	g_test_add_func("/cvr-default-e2e/separate-directories-independent",
			test_separate_directories_migrate_independently);
	g_test_add_func("/cvr-default-e2e/live-close-no-resurrection",
			test_live_close_never_resurrects);
	status = g_test_run();
	return status;
}
