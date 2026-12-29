/* Holds a playlist editor bottom button under XTest, asserts the skinned
 * popup tracks the pointer and applies the highlighted action, with and
 * without a window manager imposing placement policy (see mini-wm.c). */
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#include "test-spawn-common.h"
#include "test-x11-capture.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

/* SUB button logical region: x [41,66), y [H-29,H-11); popup: 25 wide,
 * 4 items * 18 px tall, placed at (xpos + 41 - 1, ypos + H - 4*18 - 11 - 1). */
#define PLAYLIST_ENTRIES 40
#define SUB_POPUP_ITEMS 4
#define SUB_POPUP_WIDTH 25
#define SUB_POPUP_HEIGHT (SUB_POPUP_ITEMS * 18)
#define SUB_BUTTON_LOGICAL_X 53
#define SUB_ITEM1_LOGICAL_Y 27

#define POPUP_WAIT_ATTEMPTS 100
#define HIGHLIGHT_DIFF_THRESHOLD 50
#define PLAYLIST_CLEAR_DIFF_THRESHOLD 500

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

/* New viewable window of the expected size, mapped since the baseline
 * snapshot was taken. */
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

static Window wait_for_popup(Display *display, Window *before,
			     guint before_count, gint scale)
{
	Window popup = None;
	guint attempt;

	for (attempt = 0; attempt < POPUP_WAIT_ATTEMPTS; attempt++)
	{
		popup = find_new_popup(display, before, before_count,
				       SUB_POPUP_WIDTH * scale,
				       SUB_POPUP_HEIGHT * scale);
		if (popup != None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return popup;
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

static void popup_root_origin(Display *display, Window popup, gint *x,
			      gint *y)
{
	Window child;

	if (!XTranslateCoordinates(display, popup,
				   DefaultRootWindow(display), 0, 0,
				   x, y, &child))
		*x = *y = -1;
}

static Window map_obstacle(Display *display, gint x, gint y, gint width,
			   gint height)
{
	XSetWindowAttributes attrs = {
		.override_redirect = True,
		.background_pixel = 0x808080,
	};
	Window obstacle;

	obstacle = XCreateWindow(display, DefaultRootWindow(display), x, y,
				 width, height, 0, CopyFromParent, InputOutput,
				 CopyFromParent,
				 CWOverrideRedirect | CWBackPixel, &attrs);
	XMapRaised(display, obstacle);
	XSync(display, False);
	return obstacle;
}

static Display *open_input_display(const gchar *display_name)
{
	Display *display;

	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	return display;
}

static void launch_xmms(const gchar *display_name,
			const gchar *runtime_directory,
			const gchar *xmms_log, gint scale, GPid *child_out,
			Window *playlist_out)
{
	const gchar *arguments[] = { XMMS_BINARY, NULL };
	g_autofree gchar *config = g_strdup_printf(
		CONFIG "skin_scale=%d.0\nwindow_scale=%d\nskin_enlarge=FALSE\n",
		scale, scale);
	GPid child = 0;
	Display *display;
	Window playlist_window;

	test_write_config(runtime_directory, config);
	test_write_playlist(runtime_directory, PLAYLIST_ENTRIES);

	test_spawn_on_display(display_name, arguments, "HOME",
			      runtime_directory, "TMPDIR",
			      runtime_directory, xmms_log, &child);

	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	playlist_window = test_wait_for_window(display, "XMMS Playlist");
	if (playlist_window == None)
	{
		g_test_message("xmms-classic playlist window never appeared");
		*child_out = child;
		*playlist_out = None;
		return;
	}
	g_usleep(500000);

	*child_out = child;
	*playlist_out = playlist_window;
}

/* Full interaction: hold the SUB button, watch the popup appear at the
 * requested spot, drag the highlight to an item, release, and verify the
 * action ran. Measurements are collected so one run reports the complete
 * picture instead of bailing at the first broken step. */
static void run_popup_interaction(const gchar *test_label,
				  gboolean with_window_manager, gint scale)
{
	GPid xvfb_pid = 0, wm_pid = 0, child = 0;
	gchar *display_name = NULL, *runtime_directory = NULL;
	gchar *xmms_log = NULL;
	Display *display = NULL;
	Window playlist_window = None, popup = None, obstacle = None;
	Window *before = NULL;
	guint before_count = 0;
	XWindowAttributes playlist_attributes;
	XImage *playlist_baseline = NULL, *playlist_after = NULL;
	XImage *popup_initial = NULL, *popup_moved = NULL;
	gint playlist_h = 0;
	gint wx = 0, wy = 0;
	gint expect_x, expect_y, button_x, button_y;
	gint popup_x = -1, popup_y = -1;
	glong highlight_diffs = -1, clear_diffs = -1;
	gboolean failed = FALSE;
	GError *error = NULL;

	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}

	runtime_directory = g_dir_make_tmp("xmms-popup-interaction-XXXXXX",
					   &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	xmms_log = g_build_filename(runtime_directory, "xmms.log", NULL);

	if (with_window_manager)
	{
		if (!test_launch_mini_wm(display_name, runtime_directory,
					 &wm_pid))
		{
			failed = TRUE;
			goto cleanup;
		}
	}

	launch_xmms(display_name, runtime_directory, xmms_log, scale, &child,
		    &playlist_window);
	if (playlist_window == None)
	{
		g_test_message("%s: FAIL xmms-classic playlist window never appeared",
			       test_label);
		failed = TRUE;
		test_dump_log_tail(xmms_log, test_label);
		goto cleanup;
	}
	display = open_input_display(display_name);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	test_wait_for_stable_frame(display, playlist_window, &playlist_baseline);
	g_assert_true(XGetWindowAttributes(display, playlist_window,
					   &playlist_attributes));
	playlist_h = playlist_attributes.height;
	popup_root_origin(display, playlist_window, &wx, &wy);

	/* Button centre and popup target, per playlistwin_press(). */
	button_x = wx + SUB_BUTTON_LOGICAL_X * scale;
	button_y = wy + playlist_h - 20 * scale;
	expect_x = wx + 40 * scale;
	expect_y = wy + playlist_h - (SUB_POPUP_HEIGHT + 12) * scale;

	root_children(display, &before, &before_count);

	/* Cancel over SUB_ALL. The normal release below must still clear tracks. */
	for (gint i = 0; i < 2; i++)
	{
		guint attempt;

		test_fake_pointer(display, button_x, button_y);
		test_fake_button(display, Button1, TRUE);
		popup = wait_for_popup(display, before, before_count, scale);
		g_assert_cmpuint(popup, !=, None);
		popup_root_origin(display, popup, &popup_x, &popup_y);
		test_fake_pointer(display, popup_x + 12 * scale,
				  popup_y + SUB_ITEM1_LOGICAL_Y * scale);
		g_usleep(100000);
		if (i == 0)
		{
			KeyCode esc = XKeysymToKeycode(display, XK_Escape);

			XSetInputFocus(display, playlist_window, RevertToParent,
				       CurrentTime);
			XTestFakeKeyEvent(display, esc, True, 0);
			XTestFakeKeyEvent(display, esc, False, 0);
			XSync(display, False);
		}
		else
		{
			test_fake_button(display, Button3, TRUE);
			test_fake_button(display, Button3, FALSE);
		}
		for (attempt = 0; attempt < POPUP_WAIT_ATTEMPTS; attempt++)
		{
			if (popup_gone(display, before, before_count))
				break;
			g_usleep(WINDOW_WAIT_DELAY_US);
		}
		test_fake_button(display, Button1, FALSE);
		if (attempt == POPUP_WAIT_ATTEMPTS)
		{
			g_test_message("Popup stayed open after %s",
				       i == 0 ? "Escape" : "right click");
			failed = TRUE;
		}
		test_wait_for_stable_frame(display, playlist_window, &playlist_after);
		clear_diffs = test_count_pixel_diffs(playlist_baseline, playlist_after);
		g_assert_cmpint(clear_diffs, <=, PLAYLIST_CLEAR_DIFF_THRESHOLD);
		XDestroyImage(playlist_after);
		playlist_after = NULL;
	}

	test_fake_pointer(display, button_x, button_y);
	test_fake_button(display, Button1, TRUE);
	g_test_message("%s: holding SUB at %d,%d", test_label, button_x,
		       button_y);

	popup = wait_for_popup(display, before, before_count, scale);
	g_test_message("%s: popup window 0x%lx", test_label,
		       (unsigned long) popup);
	if (popup == None)
	{
		g_test_message("%s: FAIL popup did not appear", test_label);
		failed = TRUE;
	}

	if (popup != None)
	{
		/* Settle the map dance, then verify placement. */
		test_wait_for_stable_frame(display, popup, &popup_initial);
		popup_root_origin(display, popup, &popup_x, &popup_y);
		g_test_message("%s: popup origin %d,%d (expected %d,%d)",
			       test_label, popup_x, popup_y, expect_x,
			       expect_y);
		if (abs(popup_x - expect_x) > 2 || abs(popup_y - expect_y) > 2)
		{
			g_test_message("%s: FAIL popup placement off",
				       test_label);
			failed = TRUE;
		}

		/* Track off and back onto a partly covered popup. */
		obstacle = map_obstacle(display, popup_x + 22 * scale, popup_y,
					120, SUB_POPUP_HEIGHT * scale);
		test_fake_pointer(display, wx + 10, wy + 10);
		g_usleep(60000);
		test_fake_pointer(display, popup_x + 12 * scale,
				  popup_y + SUB_ITEM1_LOGICAL_Y * scale);
		test_wait_for_stable_frame(display, popup, &popup_moved);
		highlight_diffs = test_count_pixel_diffs(popup_initial,
						    popup_moved);
		g_test_message("%s: highlight tracking diff: %ld",
			       test_label, highlight_diffs);
		if (highlight_diffs <= HIGHLIGHT_DIFF_THRESHOLD)
		{
			g_test_message("%s: FAIL highlight does not track",
				       test_label);
			failed = TRUE;
		}
		XDestroyWindow(display, obstacle);
		obstacle = None;
		XSync(display, False);
	}

	/* Release on the item: SUB_ALL clears the playlist. */
	test_fake_button(display, Button1, FALSE);

	{
		guint attempt;

		for (attempt = 0; attempt < POPUP_WAIT_ATTEMPTS; attempt++)
		{
			if (popup_gone(display, before, before_count))
				break;
			g_usleep(WINDOW_WAIT_DELAY_US);
		}
		g_test_message("%s: popup gone after release: %s", test_label,
			       attempt < POPUP_WAIT_ATTEMPTS ? "yes" : "NO");
		if (attempt >= POPUP_WAIT_ATTEMPTS)
		{
			g_test_message("%s: FAIL popup stuck after release",
				       test_label);
			failed = TRUE;
		}
	}

	if (popup != None)
	{
		test_wait_for_stable_frame(display, playlist_window,
				      &playlist_after);
		clear_diffs = test_count_pixel_diffs(playlist_baseline,
						playlist_after);
		g_test_message("%s: playlist clear diff: %ld", test_label,
			       clear_diffs);
		if (clear_diffs <= PLAYLIST_CLEAR_DIFF_THRESHOLD)
		{
			g_test_message("%s: FAIL popup action not applied",
				       test_label);
			failed = TRUE;
		}
	}

	g_test_message("%s: xmms-classic alive at end: %s", test_label,
		       test_child_alive(child) ? "yes" : "NO");
	if (!test_child_alive(child))
	{
		g_test_message("%s: FAIL xmms-classic died during interaction",
			       test_label);
		failed = TRUE;
	}

	test_dump_log_tail(xmms_log, test_label);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_false(failed);

cleanup:
	if (obstacle != None && display)
		XDestroyWindow(display, obstacle);
	if (popup_initial)
		XDestroyImage(popup_initial);
	if (popup_moved)
		XDestroyImage(popup_moved);
	if (playlist_baseline)
		XDestroyImage(playlist_baseline);
	if (playlist_after)
		XDestroyImage(playlist_after);
	if (before)
		XFree(before);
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

static void test_popup_interaction_with_wm(void)
{
	run_popup_interaction("wm", TRUE, 1);
}

static void test_popup_interaction_wm_less(void)
{
	run_popup_interaction("wm-less", FALSE, 1);
}

static void test_popup_interaction_scale2(void)
{
	run_popup_interaction("scale2", FALSE, 2);
}

int main(int argc, char **argv)
{
	setlinebuf(stdout);
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/popup-interaction/highlight-and-select-with-wm",
			test_popup_interaction_with_wm);
	g_test_add_func("/popup-interaction/highlight-and-select-wm-less",
			test_popup_interaction_wm_less);
	g_test_add_func("/popup-interaction/highlight-and-select-scale2",
			test_popup_interaction_scale2);

	return g_test_run();
}
