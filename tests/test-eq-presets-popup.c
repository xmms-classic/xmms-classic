/* Checks that the equalizer presets flyout anchors to its button when
 * the display has a device scale factor above one. */
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#include "test-spawn-common.h"
#include "test-x11-capture.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define POPUP_WAIT_ATTEMPTS 100
#define POPUP_WAIT_DELAY_US 20000

#define CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"equalizer_x=20\n" \
	"equalizer_y=150\n" \
	"equalizer_visible=TRUE\n" \
	"playlist_visible=FALSE\n" \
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

static Window find_new_large_popup(Display *display, Window *before,
				   guint before_count)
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
		if (attributes.width < 50 || attributes.height < 50)
			continue;
		match = after[i];
	}
	if (after)
		XFree(after);
	return match;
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

static void run_eq_presets_popup_scale(void)
{
	GPid xvfb_pid = 0, child = 0;
	gchar *display_name = NULL, *runtime_directory = NULL;
	gchar *xmms_log = NULL;
	gchar *saved_scale;
	Display *display = NULL;
	Window eq_window = None, popup = None;
	Window *before = NULL;
	guint before_count = 0;
	XWindowAttributes eq_attributes;
	gint wx = 0, wy = 0, popup_x = -1, popup_y = -1;
	gint button_x, button_y;
	gboolean failed = FALSE;
	GError *error = NULL;
	guint attempt;

	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}

	runtime_directory = g_dir_make_tmp("xmms-eq-popup-scale-XXXXXX",
					   &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	xmms_log = g_build_filename(runtime_directory, "xmms.log", NULL);
	test_write_config(runtime_directory, CONFIG);

	saved_scale = g_strdup(g_getenv("GDK_SCALE"));
	g_setenv("GDK_SCALE", "2", TRUE);
	{
		const gchar *arguments[] = { XMMS_BINARY, NULL };

		test_spawn_on_display(display_name, arguments, "HOME",
				      runtime_directory, "TMPDIR",
				      runtime_directory, xmms_log, &child);
	}
	if (saved_scale)
		g_setenv("GDK_SCALE", saved_scale, TRUE);
	else
		g_unsetenv("GDK_SCALE");
	g_free(saved_scale);

	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	eq_window = test_wait_for_window(display, "XMMS Equalizer");
	if (eq_window == None)
	{
		g_test_message("equalizer window never appeared");
		failed = TRUE;
		goto cleanup;
	}
	g_usleep(500000);
	g_assert_true(XGetWindowAttributes(display, eq_window,
					   &eq_attributes));
	popup_root_origin(display, eq_window, &wx, &wy);
	button_x = wx + (gint) ((217.0 + 22.0) * eq_attributes.width / 275.0);
	button_y = wy + (gint) ((18.0 + 6.0) * eq_attributes.height / 116.0);

	root_children(display, &before, &before_count);
	test_fake_pointer(display, button_x, button_y);
	test_fake_button(display, Button1, TRUE);
	test_fake_button(display, Button1, FALSE);
	for (attempt = 0; attempt < POPUP_WAIT_ATTEMPTS; attempt++)
	{
		popup = find_new_large_popup(display, before, before_count);
		if (popup != None)
			break;
		g_usleep(POPUP_WAIT_DELAY_US);
	}
	if (popup == None)
	{
		g_test_message("presets popup did not appear");
		failed = TRUE;
		goto cleanup;
	}
	popup_root_origin(display, popup, &popup_x, &popup_y);
	g_test_message("eq window %d,%d %dx%d button %d,%d popup %d,%d",
		       wx, wy, eq_attributes.width, eq_attributes.height,
		       button_x, button_y, popup_x, popup_y);
	if (popup_x < wx - 16 || popup_x > wx + eq_attributes.width)
	{
		g_test_message("presets popup placed away from button");
		failed = TRUE;
	}

cleanup:
	test_dump_log_tail(xmms_log, "eq-popup-scale");
	if (before)
		XFree(before);
	if (child)
		test_terminate_child(child);
	if (display)
		XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
	g_free(xmms_log);
	test_terminate_child(xvfb_pid);
	g_free(display_name);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_false(failed);
}

int main(int argc, char **argv)
{
	setlinebuf(stdout);
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/eq-presets-popup/hidpi-anchor",
			run_eq_presets_popup_scale);

	return g_test_run();
}
