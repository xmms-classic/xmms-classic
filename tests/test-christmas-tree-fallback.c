/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#include "libxmms/visclient.h"
#include "audio_analysis.h"
#include "placeholder.h"

#ifndef VIS_CHRISTMAS_TREE_MODULE
#define VIS_CHRISTMAS_TREE_MODULE \
	"../plugins/VisClient/libchristmas_santa_dj_vis.so"
#endif

typedef struct
{
	guint width;
	guint height;
	guint8 *pixels;
	guint presented_width;
	guint presented_height;
	guint present_count;
	gboolean accept;
	gboolean keep_awake_known;
	gboolean keep_awake_requested;
	guint keep_awake_calls;
} FakeHost;

typedef struct
{
	guint green;
	guint sky;
	guint warm;
	guint snow;
	guint bright;
} ColourCounts;

static gboolean fake_present(gpointer user_data, const guint8 *pixels,
			     guint width, guint height, guint stride)
{
	FakeHost *fake = user_data;

	if (!fake->accept)
		return FALSE;
	g_free(fake->pixels);
	fake->pixels = g_malloc((gsize) width * height * 4);
	if (stride == width * 4)
		memcpy(fake->pixels, pixels, (gsize) width * height * 4);
	else
	{
		guint row;

		for (row = 0; row < height; row++)
			memcpy(fake->pixels + (gsize) row * width * 4,
			       pixels + (gsize) row * stride,
			       (gsize) width * 4);
	}
	fake->presented_width = width;
	fake->presented_height = height;
	fake->present_count++;
	return TRUE;
}

static void fake_get_size(gpointer user_data, guint *width, guint *height)
{
	FakeHost *fake = user_data;

	*width = fake->width;
	*height = fake->height;
}

static void fake_request_keep_awake(gpointer user_data, gboolean enabled)
{
	FakeHost *fake = user_data;

	fake->keep_awake_known = TRUE;
	fake->keep_awake_requested = enabled;
	fake->keep_awake_calls++;
}

static void setup_host(XmmsVisClientHost *host, FakeHost *fake,
		       guint width, guint height)
{
	memset(fake, 0, sizeof (*fake));
	fake->width = width;
	fake->height = height;
	fake->accept = TRUE;
	memset(host, 0, sizeof (*host));
	host->size = sizeof (*host);
	host->abi_version = XMMS_VIS_CLIENT_ABI_VERSION;
	host->width = width;
	host->height = height;
	host->user_data = fake;
	host->present_rgba = fake_present;
	host->get_size = fake_get_size;
	host->gl_available = FALSE;
	host->request_keep_awake = fake_request_keep_awake;
}

static void fill_frame(XmmsVisClientFrame *frame, gint16 *freq,
		       gboolean valid)
{
	memset(frame, 0, sizeof (*frame));
	frame->wants = XMMS_VIS_CLIENT_WANT_FREQ;
	frame->freq_channels = 1;
	frame->freq[0] = freq;
	frame->freq_bins = XMMS_VIS_CLIENT_FREQ_BINS;
	frame->flags = valid ? XMMS_VIS_CLIENT_FRAME_VALID : 0;
}

static ColourCounts count_colours(const guint8 *pixels, guint width,
				  guint height, guint stride)
{
	ColourCounts colours = { 0, 0, 0, 0, 0 };
	guint x;
	guint y;

	for (y = 0; y < height; y += 2)
	{
		const guint8 *row = pixels + (gsize) y * stride;

		for (x = 0; x < width; x += 2)
		{
			const guint8 *pixel = row + (gsize) x * 4;
			guint8 red = pixel[0];
			guint8 green = pixel[1];
			guint8 blue = pixel[2];
			guint8 peak = MAX(red, MAX(green, blue));

			if (peak > 160)
				colours.bright++;
			if (green > 30 && green > red + 10 &&
			    green > blue + 10)
				colours.green++;
			if (blue > 20 && blue > red + 8 && blue > green + 4)
				colours.sky++;
			if (red > 120 && green > 130 && blue > 140 &&
			    blue >= red)
				colours.snow++;
			if (red > 120 && red > blue + 40)
				colours.warm++;
		}
	}
	return colours;
}

static void assert_colours_visible(const FakeHost *fake)
{
	ColourCounts colours;

	g_assert_nonnull(fake->pixels);
	g_assert_cmpuint(fake->presented_width, >, 0);
	g_assert_cmpuint(fake->presented_height, >, 0);
	colours = count_colours(fake->pixels, fake->presented_width,
				fake->presented_height,
				fake->presented_width * 4);
	g_assert_cmpuint(colours.green, >=, 40);
	g_assert_cmpuint(colours.sky, >=, 80);
	g_assert_cmpuint(colours.warm, >=, 8);
	g_assert_cmpuint(colours.snow, >=, 8);
	g_assert_cmpuint(colours.bright, >=, 8);
}

static gchar *make_data_root(void)
{
	gchar *root = g_dir_make_tmp("xmms-christmas-fallback-XXXXXX", NULL);

	g_assert_nonnull(root);
	return root;
}

static void write_corrupt_asset(const gchar *root)
{
	gchar *plugin_dir = g_build_filename(root, "christmas_santa_dj", NULL);
	gchar *target = g_build_filename(plugin_dir, "christmas_santa_dj.glb",
					 NULL);
	gboolean written;

	g_assert_cmpint(g_mkdir_with_parents(plugin_dir, 0700), ==, 0);
	written = g_file_set_contents(target, "not a glTF file", -1, NULL);
	g_assert_true(written);
	g_free(target);
	g_free(plugin_dir);
}

static void cleanup_data_root(const gchar *root)
{
	gchar *plugin_dir = g_build_filename(root, "christmas_santa_dj", NULL);
	gchar *target = g_build_filename(plugin_dir, "christmas_santa_dj.glb",
					 NULL);

	g_unlink(target);
	g_rmdir(plugin_dir);
	g_rmdir(root);
	g_free(target);
	g_free(plugin_dir);
}

static void test_cpu_placeholder_output(void)
{
	const guint width = 320;
	const guint height = 240;
	const guint stride = width * 4;
	guint8 *idle_pixels = g_malloc0((gsize) stride * height);
	guint8 *active_pixels = g_malloc0((gsize) stride * height);
	ChristmasAudioAnalysis idle = { 0 };
	ChristmasAudioAnalysis active = { 0 };
	ColourCounts idle_colours;
	ColourCounts active_colours;

	idle.time = 1.0f;
	active = idle;
	active.bass = 0.7f;
	active.mid = 0.8f;
	active.treble = 0.6f;
	active.energy = 0.8f;
	active.beat_surge = 1.0f;
	active.star_pulse = 1.0f;
	active.light_twinkle = 1.0f;
	active.idle_mix = 0.0f;
	christmas_placeholder_fill(idle_pixels, width, height, stride, &idle);
	christmas_placeholder_fill(active_pixels, width, height, stride,
				   &active);
	idle_colours = count_colours(idle_pixels, width, height, stride);
	active_colours = count_colours(active_pixels, width, height, stride);
	g_assert_cmpuint(idle_colours.green, >=, 40);
	g_assert_cmpuint(idle_colours.sky, >=, 80);
	g_assert_cmpuint(idle_colours.warm, >=, 8);
	g_assert_cmpuint(idle_colours.snow, >=, 8);
	g_assert_cmpuint(idle_colours.bright, >=, 8);
	g_assert_cmpuint(active_colours.bright, >, idle_colours.bright);
	g_assert_cmpint(memcmp(idle_pixels, active_pixels,
			       (size_t) stride * height), !=, 0);
	g_free(idle_pixels);
	g_free(active_pixels);
}

static void test_offscreen_buffer_path_smoke(void)
{
	GError *error = NULL;
	GModule *module = NULL;
	const XmmsVisClient *info;
	XmmsVisClientHost host;
	FakeHost fake;
	XmmsVisClientFrame frame;
	gint16 freq[XMMS_VIS_CLIENT_FREQ_BINS];
	guint i;

	g_unsetenv("XMMS_DATA_DIR");
	info = xmms_vis_client_module_open(VIS_CHRISTMAS_TREE_MODULE, &module, &error);
	g_assert_no_error(error);
	g_assert_nonnull(info);
	memset(freq, 0, sizeof (freq));
	for (i = 0; i < XMMS_VIS_CLIENT_FREQ_BINS; i++)
		freq[i] = 22000;
	setup_host(&host, &fake, 320, 240);
	g_assert_true(info->init(&host));
	fill_frame(&frame, freq, TRUE);
	for (i = 0; i < 6; i++)
	{
		info->render(&frame);
		g_usleep(15000);
	}
	g_assert_cmpuint(fake.present_count, >, 0);
	g_assert_cmpuint(fake.presented_width, ==, 320);
	g_assert_cmpuint(fake.presented_height, ==, 240);
	assert_colours_visible(&fake);
	fake.width = 480;
	fake.height = 320;
	info->render(&frame);
	g_assert_cmpuint(fake.presented_width, ==, 480);
	g_assert_cmpuint(fake.presented_height, ==, 320);
	assert_colours_visible(&fake);
	info->cleanup();
	g_assert_true(info->init(&host));
	info->render(&frame);
	assert_colours_visible(&fake);
	info->cleanup();
	g_module_close(module);
	g_free(fake.pixels);
}

static void test_egl_failure_fallback(void)
{
	GError *error = NULL;
	GModule *module = NULL;
	const XmmsVisClient *info;
	XmmsVisClientHost host;
	FakeHost fake;
	XmmsVisClientFrame frame;
	gint16 freq[XMMS_VIS_CLIENT_FREQ_BINS];
	gchar *old_vendor_dirs;
	guint i;

	if (!g_test_subprocess())
	{
		old_vendor_dirs =
			g_strdup(g_getenv("__EGL_VENDOR_LIBRARY_DIRS"));
		g_setenv("__EGL_VENDOR_LIBRARY_DIRS", "/nonexistent", TRUE);
		g_test_trap_subprocess(NULL, 0, 0);
		g_test_trap_assert_passed();
		if (old_vendor_dirs)
			g_setenv("__EGL_VENDOR_LIBRARY_DIRS",
				 old_vendor_dirs, TRUE);
		else
			g_unsetenv("__EGL_VENDOR_LIBRARY_DIRS");
		g_free(old_vendor_dirs);
		return;
	}
	g_unsetenv("XMMS_DATA_DIR");
	info = xmms_vis_client_module_open(VIS_CHRISTMAS_TREE_MODULE, &module, &error);
	g_assert_no_error(error);
	g_assert_nonnull(info);
	memset(freq, 0, sizeof (freq));
	for (i = 0; i < XMMS_VIS_CLIENT_FREQ_BINS; i++)
		freq[i] = 21000;
	setup_host(&host, &fake, 320, 240);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "Santa DJ: offscreen EGL unavailable*");
	g_assert_true(info->init(&host));
	g_test_assert_expected_messages();
	fill_frame(&frame, freq, TRUE);
	for (i = 0; i < 4; i++)
	{
		info->render(&frame);
		g_usleep(15000);
	}
	g_assert_cmpuint(fake.present_count, >, 0);
	g_assert_cmpuint(fake.presented_width, ==, 320);
	g_assert_cmpuint(fake.presented_height, ==, 240);
	assert_colours_visible(&fake);
	info->cleanup();
	g_module_close(module);
	g_free(fake.pixels);
}

static void run_missing_or_corrupt_fallback(gboolean corrupt)
{
	GError *error = NULL;
	GModule *module = NULL;
	const XmmsVisClient *info;
	XmmsVisClientHost host;
	FakeHost fake;
	XmmsVisClientFrame frame;
	gint16 freq[XMMS_VIS_CLIENT_FREQ_BINS];
	gchar *root = make_data_root();
	guint i;

	if (corrupt)
		write_corrupt_asset(root);
	g_setenv("XMMS_DATA_DIR", root, TRUE);
	info = xmms_vis_client_module_open(VIS_CHRISTMAS_TREE_MODULE, &module, &error);
	g_assert_no_error(error);
	g_assert_nonnull(info);
	memset(freq, 0, sizeof (freq));
	for (i = 0; i < XMMS_VIS_CLIENT_FREQ_BINS; i++)
		freq[i] = 20000;
	setup_host(&host, &fake, 320, 240);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      corrupt ? "Santa DJ: Invalid glTF*" :
					"Santa DJ: Could not read*");
	g_assert_true(info->init(&host));
	g_test_assert_expected_messages();
	fill_frame(&frame, freq, TRUE);
	for (i = 0; i < 4; i++)
	{
		info->render(&frame);
		g_usleep(15000);
	}
	g_assert_cmpuint(fake.present_count, >, 0);
	g_assert_cmpuint(fake.presented_width, ==, 320);
	g_assert_cmpuint(fake.presented_height, ==, 240);
	assert_colours_visible(&fake);
	fake.accept = FALSE;
	fill_frame(&frame, freq, FALSE);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "xmms-vis rejected a Santa DJ frame");
	info->render(&frame);
	g_test_assert_expected_messages();
	fake.accept = TRUE;
	fake.width = 400;
	fake.height = 300;
	fill_frame(&frame, freq, TRUE);
	info->render(&frame);
	g_assert_cmpuint(fake.presented_width, ==, 400);
	g_assert_cmpuint(fake.presented_height, ==, 300);
	assert_colours_visible(&fake);
	info->cleanup();
	g_module_close(module);
	g_free(fake.pixels);
	g_unsetenv("XMMS_DATA_DIR");
	cleanup_data_root(root);
}

static void test_missing_asset_fallback(void)
{
	run_missing_or_corrupt_fallback(FALSE);
}

static void test_corrupt_asset_fallback(void)
{
	run_missing_or_corrupt_fallback(TRUE);
}
static gboolean render_until_keep_awake(const XmmsVisClient *info, const XmmsVisClientFrame *frame,
				       FakeHost *fake, gboolean expected)
{
	for (guint i = 0; i < 600; i++) {
		while (g_main_context_iteration(NULL, FALSE));
		info->render(frame);
		if (fake->keep_awake_requested == expected) return TRUE;
		g_usleep(2000);
	}
	return FALSE;
}
static void test_keep_awake_preference(void)
{
	GError *error = NULL;
	GModule *module = NULL;
	const XmmsVisClient *info;
	XmmsVisClientHost host;
	XmmsVisClientHost old_host;
	FakeHost fake;
	XmmsVisClientFrame frame;
	gint16 freq[XMMS_VIS_CLIENT_FREQ_BINS];
	gchar *config_dir = g_build_filename(g_get_user_config_dir(), "xmms-classic", NULL);
	gchar *path = g_build_filename(config_dir, "santa-dj-keep-awake", NULL);
	gchar *contents = NULL;
	gboolean saved;
	g_unsetenv("XMMS_DATA_DIR");
	info = xmms_vis_client_module_open(VIS_CHRISTMAS_TREE_MODULE, &module, &error);
	g_assert_no_error(error);
	g_assert_nonnull(info);
	memset(freq, 0, sizeof (freq));
	for (guint i = 0; i < XMMS_VIS_CLIENT_FREQ_BINS; i++)
		freq[i] = 22000;
	fill_frame(&frame, freq, TRUE);
	setup_host(&host, &fake, 320, 240);
	old_host = host;
	old_host.size = G_STRUCT_OFFSET(XmmsVisClientHost, request_keep_awake);
	old_host.request_keep_awake = NULL;
	g_assert_true(info->init(&old_host));
	g_assert_false(fake.keep_awake_known);
	info->render(&frame);
	info->cleanup();
	setup_host(&host, &fake, 320, 240);
	g_assert_true(info->init(&host));
	g_assert_true(fake.keep_awake_known);
	g_assert_true(fake.keep_awake_requested);
	g_assert_cmpuint(fake.keep_awake_calls, ==, 1);
	g_assert_cmpint(g_mkdir_with_parents(config_dir, 0700), ==, 0);
	saved = g_file_set_contents(path, "disabled\n", -1, NULL);
	g_assert_true(saved);
	g_assert_true(render_until_keep_awake(info, &frame, &fake, FALSE));
	saved = g_file_set_contents(path, "enabled\n", -1, NULL);
	g_assert_true(saved);
	g_assert_true(render_until_keep_awake(info, &frame, &fake, TRUE));
	info->cleanup();
	g_assert_false(fake.keep_awake_requested);
	saved = g_file_get_contents(path, &contents, NULL, NULL);
	g_assert_true(saved);
	g_free(contents);
	g_unlink(path);
	g_rmdir(config_dir);
	g_free(path);
	g_free(config_dir);
	g_module_close(module);
	g_free(fake.pixels);
}

int main(int argc, char **argv)
{
	gchar *config_root;
	gint result;
	config_root = g_dir_make_tmp("xmms-christmas-config-XXXXXX", NULL);
	g_assert_nonnull(config_root);
	g_setenv("XDG_CONFIG_HOME", config_root, TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/christmas-tree/fallback/cpu-placeholder",
			test_cpu_placeholder_output);
	g_test_add_func("/christmas-tree/fallback/offscreen-buffer",
			test_offscreen_buffer_path_smoke);
	g_test_add_func("/christmas-tree/fallback/egl-failure",
			test_egl_failure_fallback);
	g_test_add_func("/christmas-tree/fallback/missing-asset",
			test_missing_asset_fallback);
	g_test_add_func("/christmas-tree/fallback/corrupt-asset",
			test_corrupt_asset_fallback);
	g_test_add_func("/christmas-tree/fallback/keep-awake",
			test_keep_awake_preference);
	result = g_test_run();
	g_rmdir(config_root);
	g_free(config_root);
	return result;
}
