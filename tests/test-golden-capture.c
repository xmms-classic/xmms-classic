/* Golden-image settle engine and capture mode for test-golden-parity. */
#include "test-golden-capture.h"

#include "test-spawn-common.h"
#include "test-x11-capture.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <unistd.h>

#define SETTLE_ATTEMPTS 100
#define SETTLE_DELAY_US 50000
#define SETTLE_MIN_RUN 4
#define SETTLE_MIN_STABLE_US (650 * 1000)

static GQuark golden_error_quark(void)
{
	return g_quark_from_static_string("golden-parity-error");
}

static void golden_child_setup(gpointer data)
{
	(void) data;
	prctl(PR_SET_PDEATHSIG, SIGKILL);
}

void golden_settle_reset(GoldenSettle *settle)
{
	settle->run = 0;
	settle->run_start_us = 0;
}

GoldenSettleDecision golden_settle_step(GoldenSettle *settle,
					gboolean changed, gint64 now_us)
{
	if (changed || settle->run == 0)
	{
		settle->run = 1;
		settle->run_start_us = now_us;
		return GOLDEN_SETTLE_HOLD;
	}
	settle->run++;
	if (settle->run >= SETTLE_MIN_RUN &&
	    now_us - settle->run_start_us >= SETTLE_MIN_STABLE_US)
		return GOLDEN_SETTLE_ACCEPT;
	return GOLDEN_SETTLE_HOLD;
}

static XImage *capture_settled_image(Display *display, Window window,
				     guint width, guint height,
				     GError **error)
{
	GoldenSettle settle;
	XImage *held = NULL;
	guint attempt;

	golden_settle_reset(&settle);
	for (attempt = 0; attempt < SETTLE_ATTEMPTS; attempt++)
	{
		XImage *current = XGetImage(display, window, 0, 0, width,
					    height, AllPlanes, ZPixmap);

		if (!current)
		{
			if (held)
				XDestroyImage(held);
			g_set_error(error, golden_error_quark(), 0,
				    "XGetImage failed for %ux%u window",
				    width, height);
			return NULL;
		}
		if (held)
		{
			gboolean changed =
				current->width != held->width ||
				current->height != held->height ||
				current->bytes_per_line !=
				held->bytes_per_line ||
				memcmp(current->data, held->data,
				       held->bytes_per_line *
				       held->height) != 0;

			if (golden_settle_step(&settle, changed,
					       g_get_monotonic_time()) ==
			    GOLDEN_SETTLE_ACCEPT)
			{
				XDestroyImage(current);
				return held;
			}
			if (changed)
			{
				XDestroyImage(held);
				held = current;
			}
			else
				XDestroyImage(current);
		}
		else
		{
			golden_settle_step(&settle, TRUE,
					   g_get_monotonic_time());
			held = current;
		}
		g_usleep(SETTLE_DELAY_US);
	}
	if (held)
		XDestroyImage(held);
	g_set_error(error, golden_error_quark(), 0,
		    "window content never settled");
	return NULL;
}

gchar *golden_capture_image_name(guint index)
{
	const GoldenWindow *window = &golden_windows[index % golden_window_count];
	const GoldenCombo *combo = &golden_combos[index / golden_window_count];

	return g_strdup_printf("%s-%s-%s", window->id, combo->label,
			       combo->shaded ? "windowshaded" : "normal");
}

static gboolean write_config(const gchar *home, const GoldenCombo *combo,
			     GError **error)
{
	gchar *directory = g_build_filename(home, ".xmms", NULL);
	gchar *filename = g_build_filename(directory, "config", NULL);
	const gchar *shaded = combo->shaded ? "TRUE" : "FALSE";
	gchar *content;
	gboolean written;

	content = g_strdup_printf("[xmms]\n"
				  "skin_scale=%s\n"
				  "skin_autoscale=FALSE\n"
				  "doublesize=%s\n"
				  "player_visible=TRUE\n"
				  "player_shaded=%s\n"
				  "playlist_visible=TRUE\n"
				  "playlist_shaded=%s\n"
				  "equalizer_visible=TRUE\n"
				  "equalizer_shaded=%s\n"
				  "playlist_width=275\n"
				  "playlist_height=232\n"
				  "player_x=30\n"
				  "player_y=30\n"
				  "equalizer_x=900\n"
				  "equalizer_y=30\n"
				  "playlist_x=30\n"
				  "playlist_y=420\n"
				  "mainwin_use_xfont=FALSE\n"
				  "save_window_positions=TRUE\n"
				  "[coverviewerxp]\n"
				  "coverviewerxp_default_applied=TRUE\n",
				  combo->scale_text,
				  combo->scale > 1.0f ? "TRUE" : "FALSE",
				  shaded, shaded, shaded);
	g_mkdir_with_parents(directory, 0700);
	written = g_file_set_contents(filename, content, -1, error);
	g_free(content);
	g_free(filename);
	g_free(directory);

	return written;
}

static gboolean launch_xmms(const gchar *binary, const gchar *home,
			    const gchar *display_name, TestLaunch *launch,
			    GError **error)
{
	gchar **environment;
	gchar *arguments[] = { (gchar *) binary, NULL };
	gboolean spawned;

	launch->pid = 0;
	launch->reaped = FALSE;
	launch->status = 0;

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", home, TRUE);
	environment = g_environ_setenv(environment, "DISPLAY", display_name,
				       TRUE);
	environment = g_environ_setenv(environment, "LC_ALL", "C", TRUE);
	environment = g_environ_setenv(environment, "LANG", "C", TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_unsetenv(environment, "GTK_PATH");
	environment = g_environ_unsetenv(environment, "GTK_MODULES");
	environment = g_environ_unsetenv(environment, "XENVIRONMENT");
	spawned = g_spawn_async(NULL, arguments, environment,
				G_SPAWN_DO_NOT_REAP_CHILD, golden_child_setup,
				NULL, &launch->pid, error);
	g_strfreev(environment);

	return spawned;
}

static void record_combo_error(GoldenCapture *capture, guint combo_index,
			       guint window_index, const gchar *message)
{
	guint image_index = combo_index * golden_window_count + window_index;

	if (!capture->errors[image_index])
		capture->errors[image_index] = g_strdup(message);
}

static void capture_combo(Display *display, const gchar *display_name,
			  const gchar *binary, guint combo_index,
			  GoldenCapture *capture)
{
	const GoldenCombo *combo = &golden_combos[combo_index];
	TestLaunch launch = { 0, FALSE, 0 };
	GError *error = NULL;
	gchar *home;
	guint w;

	home = g_dir_make_tmp("xmms-golden-XXXXXX", NULL);
	if (!home)
	{
		for (w = 0; w < golden_window_count; w++)
			record_combo_error(capture, combo_index, w,
					   "cannot create a temporary HOME");
		return;
	}
	if (!write_config(home, combo, &error))
	{
		for (w = 0; w < golden_window_count; w++)
			record_combo_error(capture, combo_index, w,
					   error->message);
		g_clear_error(&error);
		test_remove_tree(home);
		g_free(home);
		return;
	}

	XSync(display, False);
	test_reset_x_error();

	if (!launch_xmms(binary, home, display_name, &launch, &error))
	{
		for (w = 0; w < golden_window_count; w++)
			record_combo_error(capture, combo_index, w,
					   error->message);
		g_clear_error(&error);
		test_remove_tree(home);
		g_free(home);
		return;
	}

	for (w = 0; w < golden_window_count; w++)
	{
		const GoldenWindow *window = &golden_windows[w];
		guint image_index = combo_index * golden_window_count + w;
		guint expect_w, expect_h, got_w = 0, got_h = 0;
		XWindowAttributes attributes;
		XImage *image;
		Window xwindow;

		expect_w = (guint) (window->base_width * combo->scale);
		expect_h = (guint) ((combo->shaded ? GOLDEN_SHADED_HEIGHT :
				    window->base_height) * combo->scale);
		xwindow = test_wait_for_window_launch(display, window->title,
						      &launch,
						      GOLDEN_WAIT_ATTEMPTS);
		if (xwindow == None)
		{
			gchar *message;

			if (test_launch_exited(&launch))
				message = g_strdup_printf(
					"XMMS exited with status %d before "
					"the %s window appeared",
					launch.status, window->title);
			else
				message = g_strdup_printf(
					"the %s window never appeared",
					window->title);
			record_combo_error(capture, combo_index, w, message);
			g_free(message);
			continue;
		}
		if (!test_wait_for_window_geometry(display, xwindow, expect_w,
						   expect_h, &got_w, &got_h,
						   GOLDEN_WAIT_ATTEMPTS))
		{
			gchar *message = g_strdup_printf(
				"the %s window is %ux%u, expected %ux%u",
				window->title, got_w, got_h,
				expect_w, expect_h);

			record_combo_error(capture, combo_index, w, message);
			g_free(message);
			continue;
		}
		if (!XGetWindowAttributes(display, xwindow, &attributes) ||
		    attributes.x < 0 || attributes.y < 0 ||
		    attributes.x + (gint) expect_w >
		    DisplayWidth(display, DefaultScreen(display)) ||
		    attributes.y + (gint) expect_h >
		    DisplayHeight(display, DefaultScreen(display)))
		{
			record_combo_error(capture, combo_index, w,
					   "the window lies off-screen");
			continue;
		}
		image = capture_settled_image(display, xwindow, expect_w,
					      expect_h, &error);
		if (!image)
		{
			record_combo_error(capture, combo_index, w,
					   error->message);
			g_clear_error(&error);
			continue;
		}
		capture->images[image_index] = test_ximage_to_pixbuf(image);
		XDestroyImage(image);
		if (!capture->images[image_index])
			record_combo_error(capture, combo_index, w,
					   "out of memory converting pixels");
	}

	XSync(display, False);
	if (test_unexpected_x_error != 0)
	{
		gchar *message = g_strdup_printf("X error %d during capture",
						 test_unexpected_x_error);

		for (w = 0; w < golden_window_count; w++)
		{
			guint image_index = combo_index *
					    golden_window_count + w;

			if (!capture->errors[image_index])
			{
				g_clear_object(&capture->images[image_index]);
				capture->errors[image_index] =
					g_strdup(message);
			}
		}
		g_free(message);
	}

	if (!test_launch_exited(&launch))
		test_terminate_child_attempts(launch.pid, GOLDEN_WAIT_ATTEMPTS,
					      GOLDEN_WAIT_DELAY_US);
	g_spawn_close_pid(launch.pid);
	test_remove_tree(home);
	g_free(home);
}

GoldenCapture *golden_capture_new(const gchar *binary, guint count)
{
	GoldenCapture *capture = g_new0(GoldenCapture, 1);

	capture->binary = binary;
	capture->count = count;
	capture->images = g_new0(GdkPixbuf *, count);
	capture->errors = g_new0(gchar *, count);

	return capture;
}

void golden_capture_free(GoldenCapture *capture)
{
	guint index;

	if (!capture)
		return;
	for (index = 0; index < capture->count; index++)
	{
		g_clear_object(&capture->images[index]);
		g_free(capture->errors[index]);
	}
	g_free(capture->images);
	g_free(capture->errors);
	g_free(capture);
}

void golden_capture_all(const gchar *display_name, GoldenCapture *capture)
{
	Display *display;
	guint combo;

	capture->attempted = TRUE;

	display = XOpenDisplay(display_name);
	if (!display)
	{
		for (combo = 0; combo < capture->count; combo++)
		{
			if (!capture->errors[combo])
				capture->errors[combo] =
					g_strdup("cannot open the X display");
		}
		return;
	}

	for (combo = 0; combo < golden_combo_count; combo++)
		capture_combo(display, display_name, capture->binary, combo,
			      capture);

	XCloseDisplay(display);
}

int golden_capture_run_mode(int argc, char **argv)
{
	GoldenCapture *capture;
	const gchar *binary;
	const gchar *outdir;
	GPid xvfb_pid = 0;
	gchar *xvfb_display = NULL;
	guint count = golden_window_count * golden_combo_count;
	guint index;
	guint failed = 0;

	if (argc != 4)
	{
		fprintf(stderr, "usage: %s --capture <xmms-binary> "
			"<output-dir>\n", argv[0]);
		return 2;
	}
	binary = argv[2];
	outdir = argv[3];
	if (!g_file_test(binary, G_FILE_TEST_IS_EXECUTABLE))
	{
		fprintf(stderr, "error: %s is not executable\n", binary);
		return 2;
	}

	capture = golden_capture_new(binary, count);
	XSetErrorHandler(test_record_x_error);
	if (!test_start_xvfb_with_pdeathsig(GOLDEN_SCREEN_GEOMETRY, &xvfb_pid,
					    &xvfb_display, TRUE))
	{
		fprintf(stderr, "error: Xvfb is not available\n");
		golden_capture_free(capture);
		return 1;
	}

	golden_capture_all(xvfb_display, capture);
	g_mkdir_with_parents(outdir, 0755);
	for (index = 0; index < count; index++)
	{
		gchar *name = golden_capture_image_name(index);
		gchar *png_name = g_strconcat(name, ".png", NULL);
		gchar *path = g_build_filename(outdir, png_name, NULL);
		GError *error = NULL;

		if (capture->errors[index])
		{
			fprintf(stderr, "FAILED %s: %s\n", name,
				capture->errors[index]);
			failed++;
		}
		else if (!gdk_pixbuf_save(capture->images[index], path, "png",
					  &error, NULL))
		{
			fprintf(stderr, "FAILED %s: %s\n", name, error->message);
			g_clear_error(&error);
			failed++;
		}
		else
			printf("%s\n", path);
		g_free(path);
		g_free(png_name);
		g_free(name);
	}

	test_terminate_child_attempts(xvfb_pid, GOLDEN_WAIT_ATTEMPTS,
				      GOLDEN_WAIT_DELAY_US);
	g_free(xvfb_display);
	golden_capture_free(capture);

	if (failed)
	{
		fprintf(stderr, "%u of %u captures failed\n", failed, count);
		return 1;
	}
	printf("captured %u images into %s\n", count, outdir);
	return 0;
}
