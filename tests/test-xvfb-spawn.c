/* Xvfb startup for the GUI tests: spawn a throwaway X server and wait
 * until it accepts connections. The server must stay usable after the
 * readiness probe disconnects and must never outlive the test. */
#include "test-spawn-common.h"

#include <fcntl.h>
#include <glib.h>
#include <poll.h>
#include <signal.h>
#include <sys/prctl.h>
#include <unistd.h>

#define DISPLAYFD_TIMEOUT_MS 10000

typedef struct
{
	gint fd;
	pid_t ppid;
	gboolean pdeathsig;
} XvfbSetup;

static void x11_displayfd_child_setup(gpointer data)
{
	XvfbSetup *setup = data;
	gint null_fd;

	if (setup->fd != 3 && dup2(setup->fd, 3) < 0)
		_exit(127);
	if (setup->pdeathsig)
	{
		prctl(PR_SET_PDEATHSIG, SIGKILL);
		if (getppid() != setup->ppid)
			_exit(127);
	}
	null_fd = open("/dev/null", O_WRONLY);
	if (null_fd >= 0)
	{
		dup2(null_fd, 1);
		dup2(null_fd, 2);
		if (null_fd > 2)
			close(null_fd);
	}
}

static gssize read_display_number(gint fd, gchar *buffer, gsize size)
{
	gsize length = 0;

	while (length + 1 < size)
	{
		struct pollfd pfd;
		gssize got;

		pfd.fd = fd;
		pfd.events = POLLIN;
		pfd.revents = 0;
		if (poll(&pfd, 1, DISPLAYFD_TIMEOUT_MS) <= 0)
			break;
		got = read(fd, buffer + length, 1);
		if (got <= 0)
			break;
		if (buffer[length] == '\n')
			break;
		length++;
	}
	if (length == 0 || !g_ascii_isdigit(buffer[0]))
		return -1;
	return (gssize) length;
}

gboolean test_start_xvfb(const gchar *geometry, GPid *xvfb_pid,
			 gchar **display_name)
{
	return test_start_xvfb_with_pdeathsig(geometry, xvfb_pid,
					      display_name, TRUE);
}

gboolean test_start_xvfb_with_pdeathsig(const gchar *geometry,
					GPid *xvfb_pid,
					gchar **display_name,
					gboolean pdeathsig)
{
	gint fds[2];
	XvfbSetup setup;
	gchar *arguments[] = { (gchar *) "Xvfb", (gchar *) "-noreset",
			       (gchar *) "-displayfd", (gchar *) "3",
			       (gchar *) "-screen", (gchar *) "0",
			       (gchar *) geometry, (gchar *) "-nolisten",
			       (gchar *) "tcp", NULL };
	gchar buffer[16];
	gssize length;
	gint lock_fd;
	guint attempt;

	for (attempt = 0; attempt < 3; attempt++)
	{
		lock_fd = test_xvfb_lock();
		if (pipe(fds) != 0)
		{
			test_xvfb_unlock(lock_fd);
			return FALSE;
		}
		setup.fd = fds[1];
		setup.ppid = getpid();
		setup.pdeathsig = pdeathsig;
		if (!g_spawn_async(NULL, arguments, NULL,
				   G_SPAWN_DO_NOT_REAP_CHILD |
					   G_SPAWN_SEARCH_PATH,
				   x11_displayfd_child_setup,
				   &setup, xvfb_pid, NULL))
		{
			close(fds[0]);
			close(fds[1]);
			test_xvfb_unlock(lock_fd);
			return FALSE;
		}
		close(fds[1]);
		length = read_display_number(fds[0], buffer, sizeof(buffer));
		close(fds[0]);

		if (length <= 0)
		{
			test_terminate_child(*xvfb_pid);
			test_xvfb_unlock(lock_fd);
			continue;
		}
		buffer[length] = '\0';
		*display_name = g_strdup_printf(":%s", buffer);
		if (test_xvfb_wait_ready(*display_name))
		{
			test_xvfb_unlock(lock_fd);
			return TRUE;
		}
		g_free(*display_name);
		*display_name = NULL;
		test_terminate_child(*xvfb_pid);
		test_xvfb_unlock(lock_fd);
	}
	return FALSE;
}
