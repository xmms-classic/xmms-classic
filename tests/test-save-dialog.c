/* Save flow: choosing SAVE from the playlist popup must open a single
 * file dialog; cancelling it must not kill the player. */
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/wait.h>

#include "test-spawn-common.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

/* LOAD LIST button region (REGION_R): x [W-46,W-23), y [H-23,H-11);
 * popup: 25 wide, 3 items * 18 tall, second item = SAVE. */
#define CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"playlist_x=20\n" \
	"playlist_y=252\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=FALSE\n" \
	"skin_autoscale=FALSE\n"

#define POPUP_WAIT_ATTEMPTS 100
#define CANCEL_WATCH_ATTEMPTS 400

static void root_children(Display *display, Window **children_out,
			  guint *count_out)
{
	Window root, parent;

	g_assert_true(XQueryTree(display, DefaultRootWindow(display),
				 &root, &parent, children_out, count_out));
}

static gboolean window_in_set(Window *set, guint count, Window window)
{
	guint i;

	for (i = 0; i < count; i++)
		if (set[i] == window)
			return TRUE;
	return FALSE;
}

static gboolean popup_gone(Display *display, Window *before,
			   guint before_count)
{
	Window *after = NULL;
	guint after_count = 0;
	gboolean gone = TRUE;
	guint i;

	root_children(display, &after, &after_count);
	for (i = 0; i < after_count; i++)
	{
		XWindowAttributes attributes;

		if (window_in_set(before, before_count, after[i]))
			continue;
		if (XGetWindowAttributes(display, after[i], &attributes) &&
		    attributes.map_state != IsUnmapped)
			gone = FALSE;
	}
	if (after)
		XFree(after);
	return gone;
}

static Window find_new_popup(Display *display, Window *before,
			     guint before_count, gint width, gint height)
{
	Window *after = NULL;
	guint after_count = 0;
	Window match = None;
	guint i;

	root_children(display, &after, &after_count);
	for (i = 0; i < after_count && match == None; i++)
	{
		XWindowAttributes attributes;

		if (window_in_set(before, before_count, after[i]))
			continue;
		if (!XGetWindowAttributes(display, after[i], &attributes))
			continue;
		if (attributes.map_state != IsViewable)
			continue;
		if (abs(attributes.width - width) > 2 ||
		    abs(attributes.height - height) > 2)
			continue;
		match = after[i];
	}
	if (after)
		XFree(after);
	return match;
}

static Window wait_named_window(Display *display, const gchar *title,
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

static void fake_escape(Display *display)
{
	KeyCode escape;

	escape = XKeysymToKeycode(display, XStringToKeysym("Escape"));
	g_assert_cmpuint(escape, !=, 0);
	XTestFakeKeyEvent(display, escape, True, CurrentTime);
	XTestFakeKeyEvent(display, escape, False, CurrentTime);
	XFlush(display);
}

static void popup_root_origin(Display *display, Window popup, gint *x,
			      gint *y)
{
	Window child;

	if (!XTranslateCoordinates(display, popup,
				   DefaultRootWindow(display), 0, 0,
				   x, y, &child))
		*x = *y = -1;
}

/* Hold the LOAD LIST button, pick the SAVE item, cancel the save
 * dialog with Escape, require the player alive. The dance repeats to
 * give flaky teardown paths several chances to go bang. */
static void test_save_popup_cancel_dialog(void)
{
	GPid xvfb_pid = 0, wm_pid = 0, child = 0;
	gchar *display_name = NULL, *runtime_directory = NULL;
	gchar *xmms_log = NULL;
	Display *display = NULL;
	Window playlist_window = None;
	XWindowAttributes playlist_attributes;
	gint playlist_w = 0, playlist_h = 0;
	gint wx = 0, wy = 0;
	gboolean failed = FALSE;
	GError *error = NULL;
	const guint CYCLES = 4;
	guint cycle;

	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}

	runtime_directory = g_dir_make_tmp("xmms-save-dialog-XXXXXX", &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	xmms_log = g_build_filename(runtime_directory, "xmms.log", NULL);

	if (!test_launch_mini_wm(display_name, runtime_directory, &wm_pid))
	{
		failed = TRUE;
		goto cleanup;
	}

	test_write_config(runtime_directory, CONFIG);
	{
		const gchar *arguments[] = { XMMS_BINARY, NULL };
		GPid pid = 0;

		test_spawn_on_display(display_name, arguments, "HOME",
				      runtime_directory, "TMPDIR",
				      runtime_directory, xmms_log, &pid);
		child = pid;
	}
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	playlist_window = test_wait_for_window(display, "XMMS Playlist");
	if (playlist_window == None)
	{
		g_test_message("FAIL xmms-classic playlist window never appeared");
		failed = TRUE;
		test_dump_log_tail(xmms_log, "save");
		goto cleanup;
	}
	g_usleep(500000);

	g_assert_true(XGetWindowAttributes(display, playlist_window,
					   &playlist_attributes));
	playlist_w = playlist_attributes.width;
	playlist_h = playlist_attributes.height;
	popup_root_origin(display, playlist_window, &wx, &wy);

	for (cycle = 0; cycle < CYCLES && !failed; cycle++)
	{
		Window *before = NULL;
		guint before_count = 0;
		Window popup = None, save_dialog = None;
		gint button_x, button_y;
		gint popup_x = -1, popup_y = -1;
		guint attempt;

		g_test_message("cycle %u", cycle + 1);
		button_x = wx + playlist_w - 34;
		button_y = wy + playlist_h - 17;
		root_children(display, &before, &before_count);

		test_fake_pointer(display, button_x, button_y);
		test_fake_button(display, Button1, TRUE);

		popup = find_new_popup(display, before, before_count, 25, 54);
		for (attempt = 0;
		     popup == None && attempt < POPUP_WAIT_ATTEMPTS;
		     attempt++)
		{
			g_usleep(WINDOW_WAIT_DELAY_US);
			popup = find_new_popup(display, before, before_count,
					       25, 54);
		}
		if (popup == None)
		{
			g_test_message("FAIL popup did not appear");
			failed = TRUE;
			XFree(before);
			break;
		}

		/* Let the map dance settle before clicking an item. */
		g_usleep(500000);
		popup_root_origin(display, popup, &popup_x, &popup_y);
		g_test_message("popup origin %d,%d", popup_x, popup_y);

		/* Second item is SAVE: give the popup's poll a few cycles
		 * to move the highlight off the preselected item before
		 * releasing. */
		test_fake_pointer(display, popup_x + 12, popup_y + 27);
		g_usleep(200000);
		test_fake_button(display, Button1, FALSE);

		/* One dialog, named after the action: the old design
		 * showed a separate "Save options" type picker first,
		 * whose dropdown held a destroyed model and aborted the
		 * player when the dialog was cancelled. */
		save_dialog = wait_named_window(display, "Save playlist",
						150);
		g_test_message("save dialog: 0x%lx",
			       (unsigned long) save_dialog);
		if (save_dialog == None)
		{
			g_test_message("FAIL save dialog never appeared");
			failed = TRUE;
		}
		if (cycle == 0 &&
		    wait_named_window(display, "Save options", 25) != None)
		{
			g_test_message("FAIL extra type-picker dialog appeared");
			failed = TRUE;
		}

		if (save_dialog != None)
		{
			gint status = 0;

			g_usleep(3000000);
			fake_escape(display);
			for (attempt = 0; attempt < CANCEL_WATCH_ATTEMPTS;
			     attempt++)
			{
				if (waitpid(child, &status, WNOHANG) == child)
					break;
				g_usleep(WINDOW_WAIT_DELAY_US);
			}
			if (attempt < CANCEL_WATCH_ATTEMPTS)
			{
				g_test_message("FAIL xmms-classic died on save cancel "
					       "(sig=%d code=%d)",
					       WIFSIGNALED(status)
					       ? WTERMSIG(status) : 0,
					       WIFEXITED(status)
					       ? WEXITSTATUS(status) : -1);
				failed = TRUE;
			}
			else
				g_test_message("alive after cancel: yes");
		}

		/* The popup must be gone before the next cycle. */
		for (attempt = 0; attempt < POPUP_WAIT_ATTEMPTS; attempt++)
		{
			if (popup_gone(display, before, before_count))
				break;
			g_usleep(WINDOW_WAIT_DELAY_US);
		}
		XFree(before);
	}

	if (g_file_test(xmms_log, G_FILE_TEST_EXISTS))
	{
		gchar *log = NULL;

		if (g_file_get_contents(xmms_log, &log, NULL, NULL) &&
		    strstr(log, "CRITICAL"))
		{
			g_test_message("FAIL criticals in player log");
			failed = TRUE;
		}
		g_free(log);
	}

	test_dump_log_tail(xmms_log, "save");

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_false(failed);

cleanup:
	if (child)
		test_terminate_child(child);
	if (display)
		XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
	g_free(xmms_log);
	if (wm_pid)
		test_terminate_child(wm_pid);
	test_terminate_child(xvfb_pid);
	g_free(display_name);
}

int main(int argc, char **argv)
{
	setlinebuf(stdout);
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/save-dialog/popup-save-cancel-keeps-player",
			test_save_popup_cancel_dialog);

	return g_test_run();
}
