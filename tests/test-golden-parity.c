#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <stdio.h>
#include <string.h>

#include "test-golden-capture.h"
#include "test-spawn-common.h"
#include "test-x11-capture.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif
#ifndef GOLDEN_BASELINE_DIR
#define GOLDEN_BASELINE_DIR "baselines"
#endif

const GoldenWindow golden_windows[] = {
	{ "main", "XMMS", 275, 116 },
	{ "playlist", "XMMS Playlist", 275, 232 },
	{ "equalizer", "XMMS Equalizer", 275, 116 },
};

const GoldenCombo golden_combos[] = {
	{ "1x", "1.0", 1.0f, FALSE },
	{ "1x", "1.0", 1.0f, TRUE },
	{ "2x", "2.0", 2.0f, FALSE },
	{ "2x", "2.0", 2.0f, TRUE },
	{ "3x", "3.0", 3.0f, FALSE },
	{ "3x", "3.0", 3.0f, TRUE },
};

const guint golden_window_count = G_N_ELEMENTS(golden_windows);
const guint golden_combo_count = G_N_ELEMENTS(golden_combos);

#define GOLDEN_IMAGE_COUNT (golden_window_count * golden_combo_count)

static GoldenCapture *build_capture;
static gboolean xvfb_available;
static GPid xvfb_pid;
static gchar *xvfb_display;

static void run_settle_policy_test(void)
{
	GoldenSettle settle;
	GoldenSettleDecision decision;
	gint64 t = 1000000;
	guint i;

	golden_settle_reset(&settle);
	decision = golden_settle_step(&settle, TRUE, t);
	g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	decision = golden_settle_step(&settle, FALSE, t + 50 * 1000);
	g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	for (i = 2; i <= 8; i++)
	{
		decision = golden_settle_step(&settle, FALSE,
					      t + i * 50 * 1000);
		g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	}
	t += 9 * 50 * 1000;
	decision = golden_settle_step(&settle, TRUE, t);
	g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	for (i = 1; i <= 12; i++)
	{
		decision = golden_settle_step(&settle, FALSE,
					      t + i * 50 * 1000);
		g_assert_cmpint(decision, ==, GOLDEN_SETTLE_HOLD);
	}
	decision = golden_settle_step(&settle, FALSE, t + 13 * 50 * 1000);
	g_assert_cmpint(decision, ==, GOLDEN_SETTLE_ACCEPT);
}

static gchar *linked_binary_path(const gchar *path)
{
	gchar *contents = NULL;
	gsize length = 0;
	gchar *directory, *base, *elf;

	if (!g_file_get_contents(path, &contents, &length, NULL))
		return NULL;
	if (length < 2 || contents[0] != '#' || contents[1] != '!')
	{
		g_free(contents);
		return g_strdup(path);
	}
	g_free(contents);

	directory = g_path_get_dirname(path);
	base = g_path_get_basename(path);
	elf = g_build_filename(directory, ".libs", base, NULL);
	g_free(base);
	g_free(directory);

	return elf;
}

static void run_parity_test(void)
{
	const GoldenCapture *capture = build_capture;
	const gchar *binary = capture->binary;
	gchar *elf, *contents = NULL;
	gchar *reason = NULL;
	gsize length = 0;
	guint index;
	guint capture_errors = 0, problems = 0;

	if (!xvfb_available)
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	if (!g_file_test(binary, G_FILE_TEST_IS_EXECUTABLE))
	{
		gchar *message = g_strdup_printf(
			"current build binary not found at %s; build "
			"xmms/xmms-classic before running the gate", binary);

		g_test_skip(message);
		g_free(message);
		return;
	}
	elf = linked_binary_path(binary);
	if (!elf)
		reason = g_strdup_printf("the linked executable for %s is "
					 "missing", binary);
	else if (!g_file_get_contents(elf, &contents, &length, NULL))
		reason = g_strdup_printf("cannot read %s", elf);
	g_free(contents);
	g_free(elf);
	if (reason)
	{
		g_test_skip(reason);
		g_free(reason);
		return;
	}

	if (!build_capture->attempted)
		golden_capture_all(xvfb_display, build_capture);

	for (index = 0; index < GOLDEN_IMAGE_COUNT; index++)
	{
		if (capture->errors[index])
			capture_errors++;
	}
	if (capture_errors == GOLDEN_IMAGE_COUNT)
	{
		g_test_skip(capture->errors[0]);
		return;
	}

	for (index = 0; index < GOLDEN_IMAGE_COUNT; index++)
	{
		gchar *name = golden_capture_image_name(index);
		gchar *png_name = g_strconcat(name, ".png", NULL);
		gchar *path = g_build_filename(GOLDEN_BASELINE_DIR, png_name,
					       NULL);
		GdkPixbuf *baseline;
		GError *error = NULL;
		guint differing = 0, first_x = 0, first_y = 0;
		guint baseline_w = 0, baseline_h = 0;
		TestWindowBox exclude;
		const TestWindowBox *exclude_box = NULL;
		const GoldenWindow *window =
			&golden_windows[index % golden_window_count];
		const GoldenCombo *combo =
			&golden_combos[index / golden_window_count];

		if (!strcmp(window->id, "main") && !combo->shaded)
		{
			guint scale = (guint) combo->scale;

			exclude.x = 112 * scale;
			exclude.y = 26 * scale;
			exclude.width = 153 * scale;
			exclude.height = 8 * scale;
			exclude_box = &exclude;
		}

		if (capture->errors[index])
		{
			g_test_message("capture failed for %s: %s", name,
				       capture->errors[index]);
			problems++;
			g_free(path);
			g_free(png_name);
			g_free(name);
			continue;
		}

		baseline = gdk_pixbuf_new_from_file(path, &error);
		if (baseline)
		{
			baseline_w = gdk_pixbuf_get_width(baseline);
			baseline_h = gdk_pixbuf_get_height(baseline);
		}
		if (!baseline)
		{
			g_test_message("baseline missing for %s: %s (%s)",
				       name, path, error->message);
			problems++;
		}
		else if (gdk_pixbuf_get_n_channels(baseline) != 3 ||
			 gdk_pixbuf_get_has_alpha(baseline) ||
			 gdk_pixbuf_get_n_channels(
				 capture->images[index]) != 3 ||
			 gdk_pixbuf_get_has_alpha(capture->images[index]))
		{
			g_test_message("unexpected pixel format for %s",
				       name);
			problems++;
		}
		else if (baseline_w !=
			 gdk_pixbuf_get_width(capture->images[index]) ||
			 baseline_h !=
			 gdk_pixbuf_get_height(capture->images[index]))
		{
			g_test_message("size mismatch for %s: baseline %ux%u, "
				       "capture %ux%u", name, baseline_w,
				       baseline_h,
				       gdk_pixbuf_get_width(
					       capture->images[index]),
				       gdk_pixbuf_get_height(
					       capture->images[index]));
			problems++;
		}
		else if (!test_pixel_diff(baseline, capture->images[index],
					  exclude_box, &differing,
					  &first_x, &first_y))
		{
			g_test_message("pixel mismatch for %s: %u of %u "
				       "pixels differ, first at %u,%u", name,
				       differing, baseline_w * baseline_h,
				       first_x, first_y);
			problems++;
		}
		else
			g_test_message("%s: matches baseline (%ux%u)", name,
				       baseline_w, baseline_h);

		g_clear_error(&error);
		g_clear_object(&baseline);
		g_free(path);
		g_free(png_name);
		g_free(name);
	}

	if (problems)
		g_test_fail();
}

static void register_tests(void)
{
	g_test_add_func("/golden-parity/settle-policy",
			run_settle_policy_test);
	g_test_add_func("/golden-parity/current-build", run_parity_test);
}

int main(int argc, char **argv)
{
	gint result;

	if (argc >= 2 && !strcmp(argv[1], "--capture"))
		return golden_capture_run_mode(argc, argv);

	g_test_init(&argc, &argv, NULL);
	XSetErrorHandler(test_record_x_error);

	build_capture = golden_capture_new(XMMS_BINARY, GOLDEN_IMAGE_COUNT);
	register_tests();

	xvfb_available = test_start_xvfb_with_pdeathsig(GOLDEN_SCREEN_GEOMETRY,
							&xvfb_pid,
							&xvfb_display, TRUE);

	result = g_test_run();

	if (xvfb_available)
		test_terminate_child_attempts(xvfb_pid, GOLDEN_WAIT_ATTEMPTS,
					      GOLDEN_WAIT_DELAY_US);
	g_free(xvfb_display);
	golden_capture_free(build_capture);

	return result;
}
