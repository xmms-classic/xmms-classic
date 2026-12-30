/* Shared spawn/scaffold helpers for the integration tests that launch
 * the real xmms-classic binary on a throwaway Xvfb display. */
#include "test-spawn-common.h"

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

gint test_unexpected_x_error = 0;
static gint child_log_fd = -1;

typedef struct
{
	GSpawnChildSetupFunc func;
	gpointer data;
	pid_t ppid;
} SpawnChildSetup;

void test_set_phase(const gchar *phase)
{
	const gchar *path = g_getenv("XMMS_TEST_PHASE_FILE");

	if (path && *path &&
	    !g_file_set_contents(path, phase ? phase : "unknown", -1, NULL))
		return;
}

static void spawn_child_setup(gpointer data)
{
	SpawnChildSetup *setup = data;

	prctl(PR_SET_PDEATHSIG, SIGKILL);
	if (getppid() != setup->ppid)
		_exit(127);
	if (setup->func)
		setup->func(setup->data);
}

int test_record_x_error(Display *display, XErrorEvent *event)
{
	(void) display;
	if (event->error_code != BadWindow)
		test_unexpected_x_error = event->error_code;

	return 0;
}

void test_reset_x_error(void)
{
	test_unexpected_x_error = 0;
}

static void child_stdio_setup(gpointer data)
{
	if (child_log_fd >= 0)
	{
		dup2(child_log_fd, 1);
		dup2(child_log_fd, 2);
	}
}

void test_spawn_with_env(const gchar *const *arguments,
			 gchar **environment,
			 GSpawnChildSetupFunc child_setup,
			 gpointer user_data, GPid *child_out)
{
	GError *error = NULL;
	SpawnChildSetup setup = { child_setup, user_data, getpid() };

	g_assert_true(g_spawn_async(NULL, (gchar **) arguments, environment,
				    G_SPAWN_DO_NOT_REAP_CHILD,
				    spawn_child_setup, &setup,
				    child_out, &error));
	g_assert_no_error(error);
}

void test_spawn_on_display(const gchar *display_name,
			   const gchar *const *arguments,
			   const gchar *env1_name, const gchar *env1_value,
			   const gchar *env2_name, const gchar *env2_value,
			   const gchar *log_path, GPid *child_out)
{
	gchar **environment;

	if (log_path)
		child_log_fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND,
				    0600);
	else
		child_log_fd = -1;
	environment = g_get_environ();
	environment = g_environ_unsetenv(environment, "XDG_CURRENT_DESKTOP");
	environment = g_environ_setenv(environment, "GTK_USE_PORTAL", "0",
				       TRUE);
	environment = g_environ_setenv(environment, "GDK_DEBUG",
				       "no-portals", TRUE);
	/* Xvfb lacks Vulkan; Cairo avoids teardown aborts. */
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo",
				       TRUE);
	environment = g_environ_setenv(environment, "DISPLAY", display_name,
				       TRUE);
	if (env1_name)
		environment = g_environ_setenv(environment, env1_name,
					       env1_value, TRUE);
	if (env2_name)
		environment = g_environ_setenv(environment, env2_name,
					       env2_value, TRUE);
	test_spawn_with_env(arguments, environment, child_stdio_setup, NULL,
			    child_out);
	g_strfreev(environment);
	if (child_log_fd >= 0)
		close(child_log_fd);
	child_log_fd = -1;
}

gboolean test_launch_mini_wm(const gchar *display_name,
			     const gchar *runtime_directory, GPid *wm_pid)
{
#ifdef MINI_WM_BINARY
	const gchar *arguments[] = { MINI_WM_BINARY, NULL };
#else
	const gchar *arguments[] = { "./mini-wm", NULL };
#endif
	gchar *log_path;
	gboolean alive;

	log_path = g_build_filename(runtime_directory, "mini-wm.log", NULL);
	test_spawn_on_display(display_name, arguments, NULL, NULL, NULL,
			      NULL, log_path, wm_pid);
	g_free(log_path);
	g_usleep(200000);
	alive = test_child_alive(*wm_pid);
	if (!alive)
		g_test_message("mini-wm exited immediately");
	return alive;
}

gboolean test_launch_exited(TestLaunch *launch)
{
	if (!launch->reaped &&
	    waitpid(launch->pid, &launch->status, WNOHANG) == launch->pid)
		launch->reaped = TRUE;

	return launch->reaped;
}

void test_terminate_child(GPid child)
{
	test_terminate_child_attempts(child, WINDOW_WAIT_ATTEMPTS,
				      WINDOW_WAIT_DELAY_US);
}

void test_terminate_child_attempts(GPid child, guint attempts,
				   guint delay_us)
{
	gint status = 0;
	guint attempt;

	kill(child, SIGTERM);
	for (attempt = 0; attempt < attempts; attempt++)
	{
		if (waitpid(child, &status, WNOHANG) == child)
			break;
		g_usleep(delay_us);
	}
	if (waitpid(child, &status, WNOHANG) != child)
	{
		kill(child, SIGKILL);
		waitpid(child, &status, 0);
	}
	g_spawn_close_pid(child);
}

gboolean test_child_alive(GPid child)
{
	gint status = 0;

	return waitpid(child, &status, WNOHANG) == 0;
}

gboolean test_wait_child_exits(GPid child)
{
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		if (!test_child_alive(child))
			return TRUE;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return FALSE;
}

void test_remove_tree(const gchar *path)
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
			test_remove_tree(child);
		else
			g_remove(child);
		g_free(child);
	}
	g_dir_close(directory);
	g_rmdir(path);
}

void test_write_config(const gchar *home, const gchar *content)
{
	gchar *directory = g_build_filename(home, ".xmms", NULL);
	gchar *filename = g_build_filename(directory, "config", NULL);
	const gchar *section = "[coverviewerxp]\n";
	const gchar *mark = "coverviewerxp_default_applied=TRUE\n";
	const gchar *hdr = strstr(content, section);
	const gchar *nl = g_str_has_suffix(content, "\n") ? "" : "\n";
	gchar *pinned;
	gboolean written;
	if (strstr(content, "coverviewerxp_default_applied="))
		pinned = g_strdup(content);
	else if (hdr)
	{
		gchar *head = g_strndup(content, (gsize) (hdr - content) +
					strlen(section));
		pinned = g_strconcat(head, mark, hdr + strlen(section), NULL);
		g_free(head);
	}
	else
		pinned = g_strconcat(content, nl, section, mark, NULL);
	g_mkdir_with_parents(directory, 0700);
	written = g_file_set_contents(filename, pinned, -1, NULL);
	g_assert_true(written);
	g_free(pinned);
	g_free(filename);
	g_free(directory);
}

void test_write_playlist(const gchar *home, gint count)
{
	gchar *directory = g_build_filename(home, ".xmms", NULL);
	gchar *filename = g_build_filename(directory, "xmms.m3u", NULL);
	GString *content;
	GError *error = NULL;
	gboolean written;
	gint i;

	g_mkdir_with_parents(directory, 0700);
	content = g_string_new("");
	for (i = 0; i < count; i++)
		g_string_append_printf(content,
				       "/tmp/xmms-wheel-entry-%02d.mp3\n", i);
	written = g_file_set_contents(filename, content->str, -1, &error);
	g_assert_true(written);
	if (error)
		g_error_free(error);

	g_string_free(content, TRUE);
	g_free(filename);
	g_free(directory);
}

gchar *test_read_resource_manager(Display *display)
{
	Atom type;
	int format;
	gulong items, remaining;
	guchar *data = NULL;
	gchar *value = NULL;

	if (XGetWindowProperty(display, DefaultRootWindow(display),
			       XA_RESOURCE_MANAGER, 0, 8192, False, XA_STRING,
			       &type, &format, &items, &remaining, &data)
	    == Success && type == XA_STRING && data)
	{
		value = g_strdup((gchar *) data);
		XFree(data);
	}
	return value;
}

void test_write_resource_manager(Display *display, const gchar *value)
{
	if (value)
		XChangeProperty(display, DefaultRootWindow(display),
				XA_RESOURCE_MANAGER, XA_STRING, 8,
				PropModeReplace, (guchar *) value,
				strlen(value));
	else
		XDeleteProperty(display, DefaultRootWindow(display),
				XA_RESOURCE_MANAGER);
	XSync(display, False);
}

Window test_find_mapped_window(Display *display, Window window,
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
		match = test_find_mapped_window(display, children[i], title);
	if (children)
		XFree(children);

	return match;
}

guint test_count_mapped_windows(Display *display, Window window,
				const gchar *title)
{
	Window root;
	Window parent;
	Window *children = NULL;
	XWindowAttributes attributes;
	guint child_count = 0;
	guint count = 0;
	guint i;
	gchar *name = NULL;

	if (XFetchName(display, window, &name) && name)
	{
		if (!strcmp(name, title) &&
		    XGetWindowAttributes(display, window, &attributes) &&
		    attributes.map_state == IsViewable)
			count++;
		XFree(name);
	}
	if (!XQueryTree(display, window, &root, &parent, &children,
			&child_count))
		return count;
	for (i = 0; i < child_count; i++)
		count += test_count_mapped_windows(display, children[i], title);
	if (children)
		XFree(children);
	return count;
}

Window test_wait_for_window(Display *display, const gchar *title)
{
	return test_wait_for_window_attempts(display, title,
					     WINDOW_WAIT_ATTEMPTS);
}

Window test_wait_for_window_attempts(Display *display, const gchar *title,
				     guint attempts)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < attempts; attempt++)
	{
		window = test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 title);
		if (window != None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}

	return window;
}

Window test_wait_for_window_launch(Display *display, const gchar *title,
				   TestLaunch *launch, guint attempts)
{
	Window window = None;
	guint attempt;
	for (attempt = 0; attempt < attempts; attempt++)
	{
		if (test_launch_exited(launch))
			return None;
		window = test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 title);
		if (window != None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}

	return window;
}

Window test_wait_for_window_gone_attempts(Display *display,
					  const gchar *title,
					  guint attempts)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < attempts; attempt++)
	{
		window = test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 title);
		if (window == None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return window;
}

void test_send_wm_close(Display *display, Window window)
{
	Atom protocols = XInternAtom(display, "WM_PROTOCOLS", False);
	Atom delete_window = XInternAtom(display, "WM_DELETE_WINDOW", False);
	XEvent event;

	memset(&event, 0, sizeof (event));
	event.xclient.type = ClientMessage;
	event.xclient.window = window;
	event.xclient.message_type = protocols;
	event.xclient.format = 32;
	event.xclient.data.l[0] = (long) delete_window;
	event.xclient.data.l[1] = CurrentTime;
	XSendEvent(display, window, False, NoEventMask, &event);
	XSync(display, False);
}

void test_dump_log_tail(const gchar *path, const gchar *label)
{
	gchar *content = NULL;
	gsize length = 0;
	gsize start = 0;
	gint newlines = 0;
	gsize i;
	if (!g_file_test(path, G_FILE_TEST_EXISTS) ||
	    !g_file_get_contents(path, &content, &length, NULL))
	{
		g_test_message("%s log: unreadable", label);
		return;
	}
	for (i = length; i > 0 && newlines <= 40; i--)
	{
		if (content[i - 1] == '\n')
		{
			start = i;
			newlines++;
		}
	}
	g_test_message("%s log tail:\n%s", label, content + start);
	g_free(content);
}

void test_fake_pointer(Display *display, gint x, gint y)
{
	XTestFakeMotionEvent(display, -1, x, y, CurrentTime);
	XFlush(display);
}

void test_fake_button(Display *display, guint button, gboolean press)
{
	XTestFakeButtonEvent(display, button, press, CurrentTime);
	XFlush(display);
}
