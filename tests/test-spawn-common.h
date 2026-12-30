/* Spawn helpers for tests that launch xmms-classic on a throwaway Xvfb. */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <sys/file.h>
#include <unistd.h>

#ifndef XMMS_TEST_SPAWN_COMMON_H
#define XMMS_TEST_SPAWN_COMMON_H

static inline gint test_xvfb_lock(void)
{
	gchar *path = g_strdup_printf("/tmp/xmms-classic-xvfb-%lu.lock",
				      (gulong) getuid());
	gint fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);

	g_free(path);
	if (fd < 0)
		return -1;
	while (flock(fd, LOCK_EX) != 0)
	{
		if (errno == EINTR)
			continue;
		close(fd);
		return -1;
	}
	return fd;
}

static inline void test_xvfb_unlock(gint fd)
{
	if (fd < 0)
		return;
	flock(fd, LOCK_UN);
	close(fd);
}

static inline gboolean test_xvfb_wait_ready(const gchar *display_name)
{
	guint attempt;

	for (attempt = 0; attempt < 300; attempt++)
	{
		Display *display = XOpenDisplay(display_name);

		if (display)
		{
			XCloseDisplay(display);
			return TRUE;
		}
		g_usleep(10000);
	}
	return FALSE;
}

#define WINDOW_WAIT_ATTEMPTS 250
#define WINDOW_WAIT_DELAY_US 20000

extern gint test_unexpected_x_error;

typedef struct
{
	GPid pid;
	gboolean reaped;
	gint status;
} TestLaunch;

int test_record_x_error(Display *display, XErrorEvent *event);
void test_reset_x_error(void);
void test_set_phase(const gchar *phase);
gboolean test_start_xvfb(const gchar *geometry, GPid *xvfb_pid,
			 gchar **display_name);
gboolean test_start_xvfb_with_pdeathsig(const gchar *geometry,
					GPid *xvfb_pid,
					gchar **display_name,
					gboolean pdeathsig);
void test_spawn_with_env(const gchar *const *arguments,
			 gchar **environment,
			 GSpawnChildSetupFunc child_setup,
			 gpointer user_data, GPid *child_out);
void test_spawn_on_display(const gchar *display_name,
			   const gchar *const *arguments,
			   const gchar *env1_name, const gchar *env1_value,
			   const gchar *env2_name, const gchar *env2_value,
			   const gchar *log_path, GPid *child_out);
gboolean test_launch_mini_wm(const gchar *display_name,
			     const gchar *runtime_directory, GPid *wm_pid);
void test_terminate_child(GPid child);
void test_terminate_child_attempts(GPid child, guint attempts,
				   guint delay_us);
gboolean test_child_alive(GPid child);
gboolean test_wait_child_exits(GPid child);
gboolean test_launch_exited(TestLaunch *launch);
void test_remove_tree(const gchar *path);
void test_write_config(const gchar *home, const gchar *content);
void test_write_playlist(const gchar *home, gint count);
gchar *test_read_resource_manager(Display *display);
void test_write_resource_manager(Display *display, const gchar *value);
Window test_find_mapped_window(Display *display, Window window,
			       const gchar *title);
guint test_count_mapped_windows(Display *display, Window window,
				const gchar *title);
Window test_wait_for_window(Display *display, const gchar *title);
Window test_wait_for_window_attempts(Display *display, const gchar *title,
				     guint attempts);
Window test_wait_for_window_launch(Display *display, const gchar *title,
				   TestLaunch *launch, guint attempts);
Window test_wait_for_window_gone_attempts(Display *display,
					  const gchar *title,
					  guint attempts);
void test_send_wm_close(Display *display, Window window);
void test_dump_log_tail(const gchar *path, const gchar *label);

void test_fake_pointer(Display *display, gint x, gint y);
void test_fake_button(Display *display, guint button, gboolean press);

#endif
