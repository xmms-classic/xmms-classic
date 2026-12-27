/* Regression tests for the Xvfb spawn helper: the server stays stable
 * across readiness probing and never outlives a test or holds its stdio
 * pipes open. */
#include "test-spawn-common.h"

#include <glib.h>
#include <glib/gstdio.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static const gchar *self_path;

static gboolean display_alive(const gchar *display_name)
{
	Display *display = XOpenDisplay(display_name);

	if (!display)
		return FALSE;
	XCloseDisplay(display);
	return TRUE;
}

static gboolean wait_display_dead(const gchar *display_name, guint seconds)
{
	guint attempt;

	for (attempt = 0; attempt < seconds * 10; attempt++)
	{
		if (!display_alive(display_name))
			return TRUE;
		g_usleep(100000);
	}
	return FALSE;
}

static void read_pid_display(const gchar *path, GPid *pid,
			     gchar **display_name)
{
	gchar *content = NULL;
	gint scanned_pid = -1;
	gchar scanned_display[32];
	gboolean loaded;
	gint fields;

	loaded = g_file_get_contents(path, &content, NULL, NULL);
	g_assert_true(loaded);
	fields = sscanf(content, "%d %31s", &scanned_pid, scanned_display);
	g_assert_cmpint(fields, ==, 2);
	g_free(content);
	*pid = (GPid) scanned_pid;
	*display_name = g_strdup(scanned_display);
}

static void write_pid_display(const gchar *path, GPid pid,
			      const gchar *display_name)
{
	gchar *content = g_strdup_printf("%d %s\n", (gint) pid, display_name);
	gboolean written;

	written = g_file_set_contents(path, content, -1, NULL);
	g_assert_true(written);
	g_free(content);
}

static int orphan_child(const gchar *path)
{
	GPid xvfb = 0;
	gchar *display_name = NULL;

	if (!test_start_xvfb("640x480x24", &xvfb, &display_name))
		_exit(1);
	write_pid_display(path, xvfb, display_name);
	g_free(display_name);
	_exit(0);
}

static int keep_child(const gchar *path)
{
	GPid xvfb = 0;
	gchar *display_name = NULL;

	if (!test_start_xvfb_with_pdeathsig("640x480x24", &xvfb, &display_name,
					   FALSE))
		_exit(1);
	write_pid_display(path, xvfb, display_name);
	g_free(display_name);
	_exit(0);
}

static void test_state_persists_across_clients(void)
{
	const gchar *value = "xmms-xvfb-lifecycle=keep";
	GPid xvfb = 0;
	gchar *display_name = NULL;
	Display *display;
	gchar *resource;

	if (!test_start_xvfb("640x480x24", &xvfb, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	test_write_resource_manager(display, value);
	XCloseDisplay(display);
	g_usleep(500000);
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	resource = test_read_resource_manager(display);
	g_assert_cmpstr(resource, ==, value);
	g_free(resource);
	XCloseDisplay(display);
	test_terminate_child(xvfb);
	g_free(display_name);
}

static void test_immediate_reopen_after_probe(void)
{
	GPid xvfb = 0;
	gchar *display_name = NULL;
	guint attempt;

	if (!test_start_xvfb("640x480x24", &xvfb, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	for (attempt = 0; attempt < 10; attempt++)
	{
		Display *display = XOpenDisplay(display_name);

		g_assert_nonnull(display);
		XCloseDisplay(display);
		g_usleep(20000);
	}
	test_terminate_child(xvfb);
	g_free(display_name);
}

static void test_dies_with_test(void)
{
	gchar *path = g_build_filename(g_get_tmp_dir(),
				       "xmms-xvfb-orphan-XXXXXX", NULL);
	gchar *arguments[] = { (gchar *) self_path, (gchar *) "--orphan-child",
			       NULL, NULL };
	gchar *template = g_strdup(path);
	gchar *display_name = NULL;
	gint fd = g_mkstemp(template);
	GPid child = 0;
	GPid xvfb;
	gboolean dead;

	g_assert_cmpint(fd, >=, 0);
	close(fd);
	g_free(path);
	arguments[2] = template;
	g_assert_true(g_spawn_async(NULL, arguments, NULL,
				    G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL,
				    &child, NULL));
	waitpid(child, NULL, 0);
	g_spawn_close_pid(child);
	read_pid_display(template, &xvfb, &display_name);
	g_unlink(template);
	g_free(template);

	dead = wait_display_dead(display_name, 5);
	if (!dead)
		kill((pid_t) xvfb, SIGKILL);
	g_assert_true(dead);
	g_free(display_name);
}

static void test_no_stdio_hold(void)
{
	gchar *name = g_build_filename(g_get_tmp_dir(),
				       "xmms-xvfb-stdio-XXXXXX", NULL);
	gchar *template = g_strdup(name);
	gchar *display_name = NULL;
	gint fd = g_mkstemp(template);
	gint fds[2];
	pid_t child;
	gint pipe_rc;
	GPid xvfb;
	gboolean eof_seen = FALSE;
	struct pollfd pfd;
	char byte;

	g_assert_cmpint(fd, >=, 0);
	close(fd);
	g_free(name);
	pipe_rc = pipe(fds);
	g_assert_cmpint(pipe_rc, ==, 0);
	child = fork();
	g_assert_cmpint(child, >=, 0);
	if (child == 0)
	{
		dup2(fds[1], 2);
		close(fds[0]);
		close(fds[1]);
		execl(self_path, self_path, "--keep-child", template,
		      (char *) NULL);
		_exit(127);
	}
	close(fds[1]);
	waitpid(child, NULL, 0);
	read_pid_display(template, &xvfb, &display_name);
	g_unlink(template);
	g_free(template);

	pfd.fd = fds[0];
	pfd.events = POLLIN | POLLHUP;
	pfd.revents = 0;
	if (poll(&pfd, 1, 2000) > 0 && read(fds[0], &byte, 1) == 0)
		eof_seen = TRUE;
	close(fds[0]);
	g_assert_true(display_alive(display_name));
	g_assert_true(eof_seen);
	kill((pid_t) xvfb, SIGTERM);
	g_free(display_name);
}

int main(int argc, char **argv)
{
	self_path = argv[0];
	if (argc == 3 && !strcmp(argv[1], "--orphan-child"))
		return orphan_child(argv[2]);
	if (argc == 3 && !strcmp(argv[1], "--keep-child"))
		return keep_child(argv[2]);

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/xvfb-lifecycle/state-persists-across-clients",
			test_state_persists_across_clients);
	g_test_add_func("/xvfb-lifecycle/immediate-reopen-after-probe",
			test_immediate_reopen_after_probe);
	g_test_add_func("/xvfb-lifecycle/dies-with-test", test_dies_with_test);
	g_test_add_func("/xvfb-lifecycle/no-stdio-hold", test_no_stdio_hold);

	return g_test_run();
}
