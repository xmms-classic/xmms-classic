#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/shape.h>
#include <X11/keysym.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#include "test-spawn-common.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define SAVED_1X_CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"equalizer_x=295\n" \
	"equalizer_y=20\n" \
	"playlist_x=20\n" \
	"playlist_y=136\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"skin_scale=1.5\n" \
	"window_scale=1\n" \
	"save_window_position=TRUE\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n"

#define DOUBLE_SCALE_CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"equalizer_x=570\n" \
	"equalizer_y=20\n" \
	"playlist_x=20\n" \
	"playlist_y=252\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"skin_scale=2.0\n" \
	"window_scale=2\n" \
	"save_window_position=TRUE\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n"

#define SINGLE_SCALE_CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"equalizer_x=295\n" \
	"equalizer_y=20\n" \
	"playlist_x=20\n" \
	"playlist_y=136\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"skin_scale=1.0\n" \
	"skin_autoscale=FALSE\n" \
	"save_window_position=TRUE\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n"

#define ABSOLUTE_SCALE2_CONFIG \
	"[xmms]\n" \
	"player_x=100\n" \
	"player_y=80\n" \
	"equalizer_x=400\n" \
	"equalizer_y=80\n" \
	"playlist_x=100\n" \
	"playlist_y=300\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"skin_scale=2.0\n" \
	"window_scale=1\n" \
	"save_window_position=TRUE\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n"

#define ZERO_ORIGIN_CONFIG \
	"[xmms]\n" \
	"player_x=0\n" \
	"player_y=0\n" \
	"equalizer_x=300\n" \
	"equalizer_y=0\n" \
	"playlist_x=0\n" \
	"playlist_y=200\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"skin_scale=1.0\n" \
	"skin_autoscale=FALSE\n" \
	"window_scale=1\n" \
	"save_window_position=TRUE\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n"

#define MALFORMED_PLAYER_CONFIG \
	"[xmms]\n" \
	"player_x=oops\n" \
	"player_y=120\n" \
	"equalizer_x=400\n" \
	"equalizer_y=200\n" \
	"playlist_x=400\n" \
	"playlist_y=400\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"skin_scale=1.0\n" \
	"skin_autoscale=FALSE\n" \
	"window_scale=1\n" \
	"save_window_position=TRUE\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n"

#define UNSET_PLAYER_CONFIG \
	"[xmms]\n" \
	"player_x=-1\n" \
	"player_y=-1\n" \
	"equalizer_x=400\n" \
	"equalizer_y=200\n" \
	"playlist_x=400\n" \
	"playlist_y=400\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"skin_scale=1.0\n" \
	"skin_autoscale=FALSE\n" \
	"window_scale=1\n" \
	"save_window_position=TRUE\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n"

typedef struct
{
	gint x, y;
	gint width, height;
} WindowBox;

typedef struct
{
	GPid xvfb_pid;
	GPid child;
	gchar *display_name;
	gchar *runtime_directory;
	gchar *log_path;
	Display *display;
	Window main_window;
	Window eq_window;
	Window playlist_window;
} Fixture;

static void measure(Display *display, Window window, WindowBox *box)
{
	XWindowAttributes attributes;
	Window child;
	int x, y;

	g_assert_true(XGetWindowAttributes(display, window, &attributes));
	g_assert_true(XTranslateCoordinates(display, window,
					    DefaultRootWindow(display),
					    0, 0, &x, &y, &child));
	box->x = x;
	box->y = y;
	box->width = attributes.width;
	box->height = attributes.height;
}

static gboolean same_box(const WindowBox *a, const WindowBox *b)
{
	return a->x == b->x && a->y == b->y &&
		a->width == b->width && a->height == b->height;
}

static void wait_for_layout(Fixture *f, WindowBox *main_box, WindowBox *eq_box,
			    WindowBox *playlist_box)
{
	WindowBox previous_main = { 0 }, previous_eq = { 0 },
		previous_playlist = { 0 };
	gint stable = 0;
	gint attempt;

	for (attempt = 0; attempt < 100 && stable < 3; attempt++)
	{
		measure(f->display, f->main_window, main_box);
		measure(f->display, f->eq_window, eq_box);
		measure(f->display, f->playlist_window, playlist_box);
		if (attempt > 0 && same_box(main_box, &previous_main) &&
		    same_box(eq_box, &previous_eq) &&
		    same_box(playlist_box, &previous_playlist))
			stable++;
		else
			stable = 0;
		previous_main = *main_box;
		previous_eq = *eq_box;
		previous_playlist = *playlist_box;
		if (stable < 3)
			g_usleep(20000);
	}
	g_assert_cmpint(stable, >=, 3);
}

static void start_fixture(Fixture *f, const gchar *config)
{
	const gchar *arguments[] = { (gchar *) XMMS_BINARY, NULL };
	GError *error = NULL;

	memset(f, 0, sizeof (*f));
	g_assert_true(test_start_xvfb("1280x1024x24", &f->xvfb_pid,
				      &f->display_name));
	f->display = XOpenDisplay(f->display_name);
	g_assert_nonnull(f->display);
	XSetErrorHandler(test_record_x_error);

	f->runtime_directory = g_dir_make_tmp("xmms-skinnedwin-layout-XXXXXX",
					      &error);
	g_assert_no_error(error);
	g_assert_nonnull(f->runtime_directory);
	test_write_config(f->runtime_directory, config);

	f->log_path = g_build_filename(f->runtime_directory, "xmms.log", NULL);
	test_spawn_on_display(f->display_name, arguments,
			      "HOME", f->runtime_directory,
			      "TMPDIR", f->runtime_directory,
			      f->log_path, &f->child);

	f->main_window = test_wait_for_window(f->display, "XMMS");
	f->eq_window = test_wait_for_window(f->display, "XMMS Equalizer");
	f->playlist_window = test_wait_for_window(f->display, "XMMS Playlist");
	g_assert_cmpuint(f->main_window, !=, None);
	g_assert_cmpuint(f->eq_window, !=, None);
	g_assert_cmpuint(f->playlist_window, !=, None);
}

static void stop_fixture(Fixture *f)
{
	test_terminate_child(f->child);
	XCloseDisplay(f->display);
	test_terminate_child(f->xvfb_pid);
	test_remove_tree(f->runtime_directory);
	g_free(f->log_path);
	g_free(f->runtime_directory);
	g_free(f->display_name);
}

static void send_ctrl_d(Display *display, Window window)
{
	KeyCode control, d;

	XSetInputFocus(display, window, RevertToParent, CurrentTime);
	control = XKeysymToKeycode(display, XK_Control_L);
	d = XKeysymToKeycode(display, XK_d);
	XTestFakeKeyEvent(display, control, True, CurrentTime);
	XTestFakeKeyEvent(display, d, True, CurrentTime);
	XTestFakeKeyEvent(display, d, False, CurrentTime);
	XTestFakeKeyEvent(display, control, False, CurrentTime);
	XSync(display, False);
}

static void assert_size_hints(Display *display, Window window, gint width,
			      gint height)
{
	XSizeHints hints;
	long supplied = 0;

	g_assert_true(XGetWMNormalHints(display, window, &hints, &supplied));
	g_assert_true(hints.flags & PMinSize);
	g_assert_true(hints.flags & PMaxSize);
	g_assert_cmpint(hints.min_width, ==, width);
	g_assert_cmpint(hints.max_width, ==, width);
	g_assert_cmpint(hints.min_height, ==, height);
	g_assert_cmpint(hints.max_height, ==, height);
}

static gint shape_width(Display *display, Window window)
{
	XRectangle *rects;
	gint count = 0, ordering = 0, width = 0, i;

	rects = XShapeGetRectangles(display, window, ShapeBounding, &count,
				    &ordering);
	if (!rects)
		return 0;
	for (i = 0; i < count; i++)
		width = MAX(width, rects[i].x + rects[i].width);
	XFree(rects);
	return width;
}

static void click_shade(Fixture *f, const WindowBox *main_box)
{
	gint scale = main_box->width / 275;
	gint x = main_box->x + 258 * scale;
	gint y = main_box->y + 7 * scale;

	test_fake_pointer(f->display, x, y);
	test_fake_button(f->display, 1, TRUE);
	test_fake_button(f->display, 1, FALSE);
	XFlush(f->display);
}

static void test_saved_1x_positions_stay_flush(void)
{
	Fixture f;
	WindowBox main_box, eq_box, playlist_box;

	start_fixture(&f, SAVED_1X_CONFIG);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(main_box.width, ==, 550);
	g_assert_cmpint(main_box.height, ==, 232);
	g_assert_cmpint(main_box.x, ==, 20);
	g_assert_cmpint(main_box.y, ==, 20);
	g_assert_cmpint(eq_box.x, ==, main_box.x + main_box.width);
	g_assert_cmpint(eq_box.y, ==, main_box.y);
	g_assert_cmpint(playlist_box.y, ==, main_box.y + main_box.height);
	g_assert_cmpint(playlist_box.x, ==, main_box.x);

	stop_fixture(&f);
}

static void test_shade_toggle_keeps_device_size(void)
{
	Fixture f;
	WindowBox main_box, eq_box, playlist_box;

	start_fixture(&f, DOUBLE_SCALE_CONFIG);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(main_box.width, ==, 550);
	g_assert_cmpint(main_box.height, ==, 232);

	click_shade(&f, &main_box);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(main_box.width, ==, 550);
	g_assert_cmpint(main_box.height, ==, 28);

	click_shade(&f, &main_box);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(main_box.width, ==, 550);
	g_assert_cmpint(main_box.height, ==, 232);

	stop_fixture(&f);
}

static void test_enlarge_updates_shape_masks(void)
{
	Fixture f;
	WindowBox main_box, eq_box, playlist_box;

	start_fixture(&f, SINGLE_SCALE_CONFIG);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(main_box.width, ==, 275);
	assert_size_hints(f.display, f.main_window, 275, 116);
	assert_size_hints(f.display, f.eq_window, 275, 116);
	g_assert_cmpint(shape_width(f.display, f.main_window), ==, 275);
	g_assert_cmpint(shape_width(f.display, f.eq_window), ==, 275);

	send_ctrl_d(f.display, f.main_window);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(main_box.width, ==, 550);
	g_assert_cmpint(eq_box.width, ==, 550);
	assert_size_hints(f.display, f.main_window, 550, 232);
	assert_size_hints(f.display, f.eq_window, 550, 232);
	assert_size_hints(f.display, f.playlist_window, 1100, 464);
	g_assert_cmpint(shape_width(f.display, f.main_window), ==, 550);
	g_assert_cmpint(shape_width(f.display, f.eq_window), ==, 550);

	send_ctrl_d(f.display, f.main_window);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(main_box.width, ==, 275);
	assert_size_hints(f.display, f.main_window, 275, 116);
	assert_size_hints(f.display, f.eq_window, 275, 116);
	assert_size_hints(f.display, f.playlist_window, 300, 232);

	stop_fixture(&f);
}

static void test_absolute_positions_survive_scale_change(void)
{
	Fixture f;
	WindowBox main_box, eq_box, playlist_box;

	start_fixture(&f, ABSOLUTE_SCALE2_CONFIG);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(main_box.x, ==, 100);
	g_assert_cmpint(main_box.y, ==, 80);
	g_assert_cmpint(eq_box.x, ==, 400);
	g_assert_cmpint(eq_box.y, ==, 80);
	g_assert_cmpint(playlist_box.x, ==, 100);
	g_assert_cmpint(playlist_box.y, ==, 300);
	g_assert_cmpint(main_box.width, ==, 550);
	g_assert_cmpint(eq_box.width, ==, 550);
	g_assert_cmpint(playlist_box.width, ==, 600);
	stop_fixture(&f);
}

static void test_explicit_zero_origin_is_preserved(void)
{
	Fixture f;
	WindowBox main_box, eq_box, playlist_box;

	start_fixture(&f, ZERO_ORIGIN_CONFIG);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(main_box.x, ==, 0);
	g_assert_cmpint(main_box.y, ==, 0);
	g_assert_cmpint(eq_box.x, ==, 300);
	g_assert_cmpint(eq_box.y, ==, 0);
	g_assert_cmpint(playlist_box.x, ==, 0);
	g_assert_cmpint(playlist_box.y, ==, 200);
	stop_fixture(&f);
}

static void test_malformed_player_uses_safe_placement(void)
{
	Fixture f;
	WindowBox main_box, eq_box, playlist_box;

	start_fixture(&f, MALFORMED_PLAYER_CONFIG);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(eq_box.x, ==, 400);
	g_assert_cmpint(eq_box.y, ==, 200);
	g_assert_cmpint(playlist_box.x, ==, 400);
	g_assert_cmpint(playlist_box.y, ==, 400);
	g_assert_cmpint(main_box.x, >=, 0);
	g_assert_cmpint(main_box.y, >=, 0);
	g_assert_cmpint(main_box.x + main_box.width, <=, 1280);
	g_assert_cmpint(main_box.y + main_box.height, <=, 1024);
	g_assert_false(main_box.x < eq_box.x + eq_box.width &&
		       eq_box.x < main_box.x + main_box.width &&
		       main_box.y < eq_box.y + eq_box.height &&
		       eq_box.y < main_box.y + main_box.height);
	g_assert_false(main_box.x < playlist_box.x + playlist_box.width &&
		       playlist_box.x < main_box.x + main_box.width &&
		       main_box.y < playlist_box.y + playlist_box.height &&
		       playlist_box.y < main_box.y + main_box.height);
	stop_fixture(&f);
}

static void test_historical_unset_migrates_without_resetting_layout(void)
{
	Fixture f;
	WindowBox main_box, eq_box, playlist_box;

	start_fixture(&f, UNSET_PLAYER_CONFIG);
	wait_for_layout(&f, &main_box, &eq_box, &playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(eq_box.x, ==, 400);
	g_assert_cmpint(eq_box.y, ==, 200);
	g_assert_cmpint(playlist_box.x, ==, 400);
	g_assert_cmpint(playlist_box.y, ==, 400);
	g_assert_cmpint(main_box.x, >=, 0);
	g_assert_cmpint(main_box.y, >=, 0);
	g_assert_cmpint(main_box.x + main_box.width, <=, 1280);
	g_assert_cmpint(main_box.y + main_box.height, <=, 1024);
	stop_fixture(&f);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/skinnedwin-layout/saved-1x-positions-stay-flush",
			test_saved_1x_positions_stay_flush);
	g_test_add_func("/skinnedwin-layout/shade-toggle-keeps-device-size",
			test_shade_toggle_keeps_device_size);
	g_test_add_func("/skinnedwin-layout/enlarge-updates-shape-masks",
			test_enlarge_updates_shape_masks);
	g_test_add_func("/skinnedwin-layout/absolute-positions-survive-scale",
			test_absolute_positions_survive_scale_change);
	g_test_add_func("/skinnedwin-layout/explicit-zero-origin-preserved",
			test_explicit_zero_origin_is_preserved);
	g_test_add_func("/skinnedwin-layout/malformed-player-safe-placement",
			test_malformed_player_uses_safe_placement);
	g_test_add_func("/skinnedwin-layout/historical-unset-migrates",
			test_historical_unset_migrates_without_resetting_layout);
	return g_test_run();
}
