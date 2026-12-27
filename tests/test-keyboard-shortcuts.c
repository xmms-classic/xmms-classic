#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include "libxmms/ctrlproto.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define WINDOW_WAIT_ATTEMPTS 100
#define WINDOW_WAIT_DELAY_US 20000

static gint unexpected_x_error;

static int record_x_error(Display *display, XErrorEvent *event)
{
	(void) display;
	if (event->error_code != BadWindow)
		unexpected_x_error = event->error_code;

	return 0;
}

static Window find_mapped_window(Display *display, Window window,
				 const gchar *title)
{
	Window root;
	Window parent;
	Window *children = NULL;
	Window match = None;
	XWindowAttributes attributes;
	guint child_count = 0;
	guint i;
	gchar *name = NULL;

	if (XFetchName(display, window, &name) && name)
	{
		if (!strcmp(name, title) &&
		    XGetWindowAttributes(display, window, &attributes) &&
		    attributes.map_state == IsViewable)
			match = window;
		XFree(name);
	}
	if (match != None)
		return match;

	if (!XQueryTree(display, window, &root, &parent, &children,
			&child_count))
		return None;
	for (i = 0; i < child_count && match == None; i++)
		match = find_mapped_window(display, children[i], title);
	if (children)
		XFree(children);

	return match;
}

static Window wait_for_window(Display *display, const gchar *title)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		window = find_mapped_window(display,
					    DefaultRootWindow(display), title);
		if (window != None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}

	return window;
}

static gboolean wait_for_window_gone(Display *display, const gchar *title)
{
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		if (find_mapped_window(display, DefaultRootWindow(display),
				       title) == None)
			return TRUE;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}

	return FALSE;
}

static void send_key(Display *display, Window window, KeySym keysym,
		     guint modifiers)
{
	KeyCode key, mods[3];
	guint count = 0, i;

	key = XKeysymToKeycode(display, keysym);
	if (modifiers & ControlMask)
		mods[count++] = XKeysymToKeycode(display, XK_Control_L);
	if (modifiers & Mod1Mask)
		mods[count++] = XKeysymToKeycode(display, XK_Alt_L);
	if (modifiers & ShiftMask)
		mods[count++] = XKeysymToKeycode(display, XK_Shift_L);
	XSetInputFocus(display, window, RevertToParent, CurrentTime);
	for (i = 0; i < count; i++)
		XTestFakeKeyEvent(display, mods[i], True, CurrentTime);
	XTestFakeKeyEvent(display, key, True, CurrentTime);
	XTestFakeKeyEvent(display, key, False, CurrentTime);
	for (i = count; i > 0; i--)
		XTestFakeKeyEvent(display, mods[i - 1], False, CurrentTime);
	XSync(display, False);
}

static gboolean wait_for_child(GPid child, gint *status)
{
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		if (waitpid(child, status, WNOHANG) == child)
			return TRUE;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}

	return FALSE;
}

static void remove_tree(const gchar *path)
{
	GDir *directory;
	const gchar *name;

	directory = g_dir_open(path, 0, NULL);
	if (!directory)
	{
		g_remove(path);
		return;
	}
	while ((name = g_dir_read_name(directory)) != NULL)
	{
		gchar *child = g_build_filename(path, name, NULL);

		if (g_file_test(child, G_FILE_TEST_IS_DIR) &&
		    !g_file_test(child, G_FILE_TEST_IS_SYMLINK))
			remove_tree(child);
		else
			g_remove(child);
		g_free(child);
	}
	g_dir_close(directory);
	g_rmdir(path);
}

static GPid spawn_xmms(const gchar *runtime_directory, gboolean trace)
{
	gchar *arguments[] = { (gchar *) XMMS_BINARY, NULL };
	gchar **environment;
	gchar *config_dir = g_build_filename(runtime_directory, ".xmms", NULL);
	gchar *config_path = g_build_filename(config_dir, "config", NULL);
	gboolean written;
	GError *error = NULL;
	GPid child = 0;

	g_mkdir_with_parents(config_dir, 0700);
	written = g_file_set_contents(config_path,
				      "[xmms]\nplaylist_visible=TRUE\n"
				      "equalizer_visible=TRUE\n"
				      "[coverviewerxp]\n"
				      "coverviewerxp_default_applied=TRUE\n",
				      -1, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	g_free(config_dir);
	g_free(config_path);

	g_autofree gchar *path = g_build_filename(runtime_directory, "trace", NULL);

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "XMMS_TRACE", trace ? "1" : "0", TRUE);
	environment = g_environ_setenv(environment, "XMMS_TRACE_FILE", path, TRUE);
	environment = g_environ_setenv(environment, "XMMS_TRACE_CORRELATION", "keyboard", TRUE);
	environment = g_environ_setenv(environment, "HOME", runtime_directory,
				       TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", runtime_directory,
				       TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	g_assert_true(g_spawn_async(NULL, arguments, environment,
				    G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL,
				    &child, &error));
	g_assert_no_error(error);
	g_strfreev(environment);
	return child;
}

static gboolean config_has_key(const gchar *runtime_directory,
			       const gchar *needle)
{
	gchar *config_path;
	gchar *contents = NULL;
	gboolean found;

	config_path = g_build_filename(runtime_directory, ".xmms", "config",
				       NULL);
	found = g_file_get_contents(config_path, &contents, NULL, NULL) &&
		strstr(contents, needle) != NULL;
	g_free(contents);
	g_free(config_path);
	return found;
}

static void stop_child(GPid child, gint *status, gboolean *exited)
{
	if (*exited)
		return;
	kill(child, SIGTERM);
	waitpid(child, status, 0);
}

static void test_main_window_activates_menu_shortcuts(void)
{
	gchar *runtime_directory;
	GError *error = NULL;
	GPid child;
	Display *display;
	Window main_window;
	Window preferences_window = None;
	gboolean exited = FALSE;
	gint status = 0;

	runtime_directory = g_dir_make_tmp("xmms-keyboard-shortcuts-XXXXXX",
					   &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);

	child = spawn_xmms(runtime_directory, FALSE);
	display = XOpenDisplay(NULL);
	g_assert_nonnull(display);
	XSetErrorHandler(record_x_error);
	main_window = wait_for_window(display, "XMMS");
	if (main_window != None)
	{
		send_key(display, main_window, XK_p, ControlMask);
		preferences_window = wait_for_window(display, "Preferences");
		send_key(display, main_window, XK_q, ControlMask);
		exited = wait_for_child(child, &status);
	}

	stop_child(child, &status, &exited);
	g_spawn_close_pid(child);
	XCloseDisplay(display);
	g_autofree gchar *path = g_build_filename(runtime_directory, "trace", NULL);

	gboolean exists = g_file_test(path, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
	remove_tree(runtime_directory);
	g_free(runtime_directory);

	g_assert_cmpint(unexpected_x_error, ==, 0);
	g_assert_cmpuint(main_window, !=, None);
	g_assert_cmpuint(preferences_window, !=, None);
	g_assert_true(exited);
}

static void test_global_shortcuts_work_from_playlist(void)
{
	gchar *runtime_directory;
	GError *error = NULL;
	GPid child;
	Display *display;
	Window main_window, playlist_window;
	gboolean hidden = FALSE, exited = FALSE;
	gint status = 0;

	runtime_directory = g_dir_make_tmp("xmms-keyboard-shortcuts-XXXXXX",
					   &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);

	child = spawn_xmms(runtime_directory, TRUE);
	display = XOpenDisplay(NULL);
	g_assert_nonnull(display);
	XSetErrorHandler(record_x_error);
	main_window = wait_for_window(display, "XMMS");
	playlist_window = wait_for_window(display, "XMMS Playlist");
	g_assert_cmpuint(main_window, !=, None);
	g_assert_cmpuint(playlist_window, !=, None);

	send_key(display, playlist_window, XK_Down, 0);
	send_key(display, playlist_window, XK_s, 0);
	send_key(display, playlist_window, XK_w, Mod1Mask);
	hidden = wait_for_window_gone(display, "XMMS");
	send_key(display, playlist_window, XK_q, ControlMask);
	exited = wait_for_child(child, &status);
	stop_child(child, &status, &exited);
	g_spawn_close_pid(child);
	XCloseDisplay(display);

	g_assert_cmpint(unexpected_x_error, ==, 0);
	g_assert_true(hidden);
	g_autofree gchar *path = g_build_filename(runtime_directory, "trace", NULL);
	g_autofree gchar *text = NULL;

	gboolean loaded = g_file_get_contents(path, &text, NULL, NULL);
	g_assert_true(loaded);
	const gchar *start = strstr(text, "\"corr\":\"keyboard\",\"stage\":\"input.arrive\"");
	g_assert_nonnull(start);
	start = strstr(start, "playlist.key.begin");
	g_assert_nonnull(start);
	g_assert_nonnull(strstr(start, "playlist.key.end"));
	g_assert_nonnull(strstr(start, "shortcut.end"));
	g_assert_true(exited);
	g_assert_true(config_has_key(runtime_directory, "shuffle=TRUE"));
	remove_tree(runtime_directory);
	g_free(runtime_directory);
}

static void test_global_shortcuts_work_from_equalizer(void)
{
	gchar *runtime_directory;
	GError *error = NULL;
	GPid child;
	Display *display;
	Window equalizer_window;
	gboolean exited = FALSE;
	gint status = 0;

	runtime_directory = g_dir_make_tmp("xmms-keyboard-shortcuts-XXXXXX",
					   &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);

	child = spawn_xmms(runtime_directory, TRUE);
	display = XOpenDisplay(NULL);
	g_assert_nonnull(display);
	XSetErrorHandler(record_x_error);
	equalizer_window = wait_for_window(display, "XMMS Equalizer");
	g_assert_cmpuint(equalizer_window, !=, None);

	send_key(display, equalizer_window, XK_s, 0);
	send_key(display, equalizer_window, XK_w, ControlMask);
	send_key(display, equalizer_window, XK_q, ControlMask);
	exited = wait_for_child(child, &status);
	stop_child(child, &status, &exited);
	g_spawn_close_pid(child);
	XCloseDisplay(display);

	g_assert_cmpint(unexpected_x_error, ==, 0);
	g_assert_true(exited);
	g_assert_true(config_has_key(runtime_directory, "shuffle=TRUE"));
	g_assert_true(config_has_key(runtime_directory, "player_shaded=TRUE"));
	remove_tree(runtime_directory);
	g_free(runtime_directory);
}

typedef struct
{
	const gchar *runtime_directory;
	gint stop;
	gint sent;
}
ControlFlood;

static gint flood_connect(const gchar *runtime_directory)
{
	struct sockaddr_un addr;
	gint fd;

	memset(&addr, 0, sizeof (addr));
	addr.sun_family = AF_UNIX;
	g_snprintf(addr.sun_path, sizeof (addr.sun_path), "%s/xmms_%s.0",
		   runtime_directory, g_get_user_name());
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0)
		return -1;
	if (connect(fd, (struct sockaddr *) &addr, sizeof (addr)) != 0)
	{
		close(fd);
		return -1;
	}
	return fd;
}
static gpointer control_flood_main(gpointer data)
{
	ControlFlood *flood = data;
	guint32 volume[2] = { 50, 50 };

	while (!g_atomic_int_get(&flood->stop))
	{
		ServerPktHeader hdr;
		struct pollfd pfd;
		gpointer reply = NULL;
		gboolean ok = FALSE;
		gint fd = flood_connect(flood->runtime_directory);

		if (fd < 0)
		{
			g_usleep(1000);
			continue;
		}
		if (!xmms_ctrl_send_request(fd, CMD_SET_VOLUME, volume,
					    sizeof (volume)))
		{
			close(fd);
			break;
		}
		pfd.fd = fd;
		pfd.events = POLLIN;
		pfd.revents = 0;
		if (poll(&pfd, 1, 1000) > 0 &&
		    xmms_ctrl_recv_reply(fd, &hdr, &reply))
			ok = TRUE;
		g_free(reply);
		close(fd);
		if (!ok)
		{
			if (g_atomic_int_get(&flood->stop))
				break;
			g_usleep(1000);
			continue;
		}
		g_atomic_int_inc(&flood->sent);
	}
	return NULL;
}
static void test_input_stays_fair_during_control_flood(void)
{
	gchar *runtime_directory;
	GError *error = NULL;
	GPid child;
	Display *display;
	Window main_window, preferences_window = None;
	ControlFlood flood;
	GThread *thread;
	gboolean exited = FALSE;
	gint status = 0, sent;
	gint64 deadline;

	runtime_directory = g_dir_make_tmp("xmms-keyboard-shortcuts-XXXXXX",
					   &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	child = spawn_xmms(runtime_directory, FALSE);
	display = XOpenDisplay(NULL);
	g_assert_nonnull(display);
	XSetErrorHandler(record_x_error);
	main_window = wait_for_window(display, "XMMS");
	g_assert_cmpuint(main_window, !=, None);
	flood.runtime_directory = runtime_directory;
	flood.stop = 0;
	flood.sent = 0;
	thread = g_thread_new("control-flood", control_flood_main, &flood);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while ((sent = g_atomic_int_get(&flood.sent)) < 5 &&
	       g_get_monotonic_time() < deadline)
		g_usleep(1000);
	g_assert_cmpint(sent, >=, 5);
	send_key(display, main_window, XK_p, ControlMask);
	preferences_window = wait_for_window(display, "Preferences");
	send_key(display, main_window, XK_q, ControlMask);
	exited = wait_for_child(child, &status);
	g_atomic_int_set(&flood.stop, 1);
	g_thread_join(thread);
	stop_child(child, &status, &exited);
	g_spawn_close_pid(child);
	XCloseDisplay(display);
	g_assert_cmpint(unexpected_x_error, ==, 0);
	g_assert_cmpuint(preferences_window, !=, None);
	g_assert_cmpint(flood.sent, >, 0);
	g_assert_true(exited);
	remove_tree(runtime_directory);
	g_free(runtime_directory);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/keyboard-shortcuts/main-window-activates-menu-shortcuts",
			test_main_window_activates_menu_shortcuts);
	g_test_add_func("/keyboard-shortcuts/global-shortcuts-work-from-playlist",
			test_global_shortcuts_work_from_playlist);
	g_test_add_func("/keyboard-shortcuts/global-shortcuts-work-from-equalizer",
			test_global_shortcuts_work_from_equalizer);
	g_test_add_func("/keyboard-shortcuts/input-fair-during-control-flood",
			test_input_stays_fair_during_control_flood);

	return g_test_run();
}
