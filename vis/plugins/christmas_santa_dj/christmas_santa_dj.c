/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "config.h"
#include "libxmms/trace.h"


#include <string.h>

#include "libxmms/visclient.h"
#include "libxmms/xmms_paths.h"
#include "xmms/i18n.h"
#include "audio_analysis.h"
#include "dialogs.h"
#include "direct_gl.h"
#include "gltf_loader.h"
#include "placeholder.h"
#include "placeholder_gl.h"
#include "render_quality.h"
#include "vis_plugin_egl.h"

#define DEFAULT_WIDTH 960
#define DEFAULT_HEIGHT 720
#define DEFAULT_REFRESH_MS 16
#define MAX_RENDER_WIDTH 1920
#define MAX_RENDER_HEIGHT 1080

typedef enum
{
	RENDER_CPU_PLACEHOLDER,
	RENDER_DIRECT_GL,
	RENDER_OFFSCREEN_EGL
} ChristmasRenderMode;

static XmmsVisClientHost *host;
static ChristmasModel *model;
static ChristmasAudioAnalysis analysis;
static VisPluginEgl offscreen;
static ChristmasRenderMode mode = RENDER_CPU_PLACEHOLDER;
static gboolean host_gl;
static gboolean present_warned;
static gboolean resize_warned;
static guint8 *placeholder_pixels;
static guint placeholder_width;
static guint placeholder_height;
static gint64 last_render;
static gboolean have_frame_time;
static gchar *test_frame_times_path;
static gboolean keep_awake_known;
static gboolean keep_awake_requested;
static ChristmasRenderQualityState render_quality;
static ChristmasRenderQuality traced_quality;

static gchar *model_path(void)
{
	return xmms_vis_plugin_asset_path("christmas_santa_dj",
					  "christmas_santa_dj.glb");
}

static const gchar *icon_path(void)
{
	static gchar *path;

	if (!path)
		path = xmms_vis_plugin_asset_path(
			"christmas_santa_dj",
			"christmas_santa_dj_icon.png");
	return path;
}

static gboolean host_has_gl(const XmmsVisClientHost *client_host)
{
	return client_host &&
	       client_host->size >=
		       G_STRUCT_OFFSET(XmmsVisClientHost, gl_available) +
			       sizeof (client_host->gl_available) &&
	       client_host->gl_available;
}

static gboolean host_make_current(void)
{
	if (!host || host->size < G_STRUCT_OFFSET(XmmsVisClientHost,
						   make_gl_current) +
					   sizeof (host->make_gl_current) ||
	    !host->make_gl_current)
		return FALSE;
	return host->make_gl_current(host->user_data);
}

static gint64 host_frame_time(void)
{
	if (host &&
	    host->size >=
		    G_STRUCT_OFFSET(XmmsVisClientHost, get_frame_time) +
			    sizeof (host->get_frame_time) &&
	    host->get_frame_time)
		return host->get_frame_time(host->user_data);
	return g_get_monotonic_time();
}

static gboolean host_can_request_keep_awake(void)
{
	return host &&
	       host->size >=
		       G_STRUCT_OFFSET(XmmsVisClientHost,
				       request_keep_awake) +
			       sizeof (host->request_keep_awake) &&
	       host->request_keep_awake;
}

static void send_keep_awake(gboolean enabled)
{
	if (!host_can_request_keep_awake())
		return;
	keep_awake_known = TRUE;
	keep_awake_requested = enabled;
	host->request_keep_awake(host->user_data, enabled);
}

static void sync_keep_awake(void)
{
	gboolean enabled;

	if (!host_can_request_keep_awake())
		return;
	enabled = santa_dj_keep_awake_enabled();
	if (!keep_awake_known || enabled != keep_awake_requested)
		send_keep_awake(enabled);
}

static gboolean read_test_frame_times(gint64 *callback_us,
				      gint64 *interval_us)
{
	g_autofree gchar *contents = NULL;
	gchar *cursor;
	gchar *end = NULL;
	gint64 callback;
	gint64 interval;

	if (!test_frame_times_path ||
	    !g_file_get_contents(test_frame_times_path, &contents, NULL, NULL))
		return FALSE;
	callback = g_ascii_strtoll(contents, &end, 10);
	if (end == contents)
		return FALSE;
	cursor = end;
	interval = g_ascii_strtoll(cursor, &end, 10);
	if (end == cursor)
		return FALSE;
	*callback_us = callback;
	*interval_us = interval;
	return TRUE;
}

static void finish_render_quality(gint64 callback_us, gint64 interval_us)
{
	ChristmasRenderQuality quality;

	read_test_frame_times(&callback_us, &interval_us);
	quality = christmas_render_quality_update(&render_quality, callback_us,
						  interval_us);
	if (quality != traced_quality)
	{
		traced_quality = quality;
		xmms_trace_stage("vis.santa.quality",
				 christmas_render_quality_name(quality));
	}
}

static void current_size(guint *width, guint *height)
{
	guint target_width = *width;
	guint target_height = *height;

	if (host &&
	    host->size >= G_STRUCT_OFFSET(XmmsVisClientHost, get_size) +
			    sizeof (host->get_size) &&
	    host->get_size)
		host->get_size(host->user_data, &target_width, &target_height);
	if (target_width == 0)
		target_width = *width;
	if (target_height == 0)
		target_height = *height;
	*width = CLAMP(target_width, 1, MAX_RENDER_WIDTH);
	*height = CLAMP(target_height, 1, MAX_RENDER_HEIGHT);
}

static gint64 update_analysis(const XmmsVisClientFrame *frame)
{
	gboolean valid;
	gboolean stale;
	gint64 now = host_frame_time();
	gint64 interval_us = have_frame_time ? now - last_render : -1;
	gdouble seconds = (now - last_render) / 1000000.0;

	if (seconds < 0.0)
		seconds = 0.0;
	last_render = now;
	have_frame_time = TRUE;
	valid = frame &&
		(frame->flags & XMMS_VIS_CLIENT_FRAME_VALID) &&
		frame->freq[0] && frame->freq_bins;
	stale = valid && (frame->flags & XMMS_VIS_CLIENT_FRAME_STALE);
	if (stale)
		christmas_audio_analysis_advance(&analysis, seconds);
	else
		christmas_audio_analysis_update(
			&analysis, valid ? frame->freq[0] : NULL,
			valid ? frame->freq_bins : 0, valid, seconds);
	return interval_us;
}

static void present_pixels(const guint8 *pixels, guint width, guint height)
{
	if (!host || !host->present_rgba || !pixels || width == 0 ||
	    height == 0)
		return;
	if (!host->present_rgba(host->user_data, pixels, width, height,
				width * 4) &&
	    !present_warned)
	{
		g_warning("xmms-vis rejected a Santa DJ frame");
		present_warned = TRUE;
	}
}

static void render_placeholder_buffer(ChristmasRenderQuality quality)
{
	guint width = placeholder_width ? placeholder_width : DEFAULT_WIDTH;
	guint height = placeholder_height ? placeholder_height :
					    DEFAULT_HEIGHT;
	guint8 *pixels;

	current_size(&width, &height);
	if (!placeholder_pixels || width != placeholder_width ||
	    height != placeholder_height)
	{
		pixels = g_try_realloc(placeholder_pixels,
				       (gsize) width * height * 4);
		if (!pixels)
			return;
		placeholder_pixels = pixels;
		placeholder_width = width;
		placeholder_height = height;
	}
	christmas_placeholder_fill_quality(placeholder_pixels, width, height,
					   width * 4, &analysis, quality);
	present_pixels(placeholder_pixels, width, height);
}

static gboolean christmas_init(XmmsVisClientHost *client_host)
{
	GError *error = NULL;
	gchar *path;

	if (!client_host || !client_host->present_rgba)
		return FALSE;
	host = client_host;
	santa_dj_preferences_init();
	christmas_audio_analysis_init(&analysis);
	last_render = host_frame_time();
	have_frame_time = FALSE;
	g_free(test_frame_times_path);
	{
		const gchar *test_path =
			g_getenv("XMMS_SANTA_DJ_TEST_FRAME_TIMES");

		test_frame_times_path = test_path && *test_path ?
			g_strdup(test_path) : NULL;
	}
	keep_awake_known = FALSE;
	keep_awake_requested = FALSE;
	present_warned = FALSE;
	resize_warned = FALSE;
	path = model_path();
	model = christmas_model_load(path, &error);
	if (!model)
	{
		g_warning("Santa DJ: %s; using CPU placeholder",
			  error ? error->message : "model unavailable");
		if (error)
			g_error_free(error);
	}
	g_free(path);
	host_gl = host_has_gl(client_host);
	if (!model)
		mode = RENDER_CPU_PLACEHOLDER;
	else if (host_gl)
		mode = RENDER_DIRECT_GL;
	else
	{
		guint width = client_host->width ? client_host->width :
						   DEFAULT_WIDTH;
		guint height = client_host->height ? client_host->height :
						     DEFAULT_HEIGHT;

		current_size(&width, &height);
		if (vis_plugin_egl_start(&offscreen, width, height))
			mode = RENDER_OFFSCREEN_EGL;
		else
		{
			g_warning("Santa DJ: offscreen EGL unavailable; "
				  "using CPU placeholder");
			mode = RENDER_CPU_PLACEHOLDER;
		}
	}
	xmms_trace_stage("vis.santa", mode == RENDER_DIRECT_GL ? "direct" :
			 mode == RENDER_OFFSCREEN_EGL ? "egl" : "placeholder");
	christmas_render_quality_init(&render_quality, DEFAULT_REFRESH_MS);
	traced_quality = CHRISTMAS_QUALITY_FULL;
	xmms_trace_stage("vis.santa.quality", "full");
	sync_keep_awake();
	return TRUE;
}

static void christmas_cleanup(void)
{
	if (keep_awake_known && host_can_request_keep_awake())
		send_keep_awake(FALSE);
	if (mode == RENDER_OFFSCREEN_EGL)
	{
		christmas_direct_gl_cleanup();
		christmas_placeholder_gl_cleanup();
		vis_plugin_egl_stop(&offscreen);
	}
	else if (host_gl && host_make_current())
	{
		christmas_direct_gl_cleanup();
		christmas_placeholder_gl_cleanup();
	}
	g_free(placeholder_pixels);
	placeholder_pixels = NULL;
	placeholder_width = 0;
	placeholder_height = 0;
	christmas_model_free(model);
	model = NULL;
	host = NULL;
	host_gl = FALSE;
	mode = RENDER_CPU_PLACEHOLDER;
	present_warned = FALSE;
	resize_warned = FALSE;
	keep_awake_known = FALSE;
	keep_awake_requested = FALSE;
	christmas_render_quality_init(&render_quality, DEFAULT_REFRESH_MS);
	traced_quality = CHRISTMAS_QUALITY_FULL;
	have_frame_time = FALSE;
	g_clear_pointer(&test_frame_times_path, g_free);
	santa_dj_preferences_shutdown();
	christmas_audio_analysis_init(&analysis);
}

static void christmas_render(const XmmsVisClientFrame *frame)
{
	guint width;
	guint height;
	gint64 frame_started;
	gint64 interval_us;
	ChristmasRenderQuality quality;

	if (!host)
		return;
	sync_keep_awake();
	interval_us = update_analysis(frame);
	quality = render_quality.quality;
	frame_started = g_get_monotonic_time();
	if (mode != RENDER_OFFSCREEN_EGL)
	{
		render_placeholder_buffer(quality);
		finish_render_quality(g_get_monotonic_time() - frame_started,
				      interval_us);
		return;
	}
	width = offscreen.width;
	height = offscreen.height;
	current_size(&width, &height);
	if ((width != offscreen.width || height != offscreen.height) &&
	    !vis_plugin_egl_resize(&offscreen, width, height) &&
	    !resize_warned)
	{
		g_warning("Santa DJ: could not resize offscreen surface");
		resize_warned = TRUE;
	}
	gint64 start = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	christmas_direct_gl_render(model, &analysis, quality);
	xmms_trace_stage_waited("vis.egl.draw", start);
	start = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	if (!vis_plugin_egl_read(&offscreen, TRUE))
	{
		g_warning("Santa DJ: offscreen readback failed; "
			  "using CPU placeholder");
		render_placeholder_buffer(quality);
		finish_render_quality(g_get_monotonic_time() - frame_started,
				      interval_us);
		return;
	}
	xmms_trace_stage_waited("vis.egl.read", start);
	present_pixels(offscreen.pixels, offscreen.width, offscreen.height);
	finish_render_quality(g_get_monotonic_time() - frame_started,
			      interval_us);
}

static void christmas_render_gl(const XmmsVisClientFrame *frame)
{
	gint64 frame_started;
	gint64 interval_us;
	ChristmasRenderQuality quality;

	if (!host)
		return;
	sync_keep_awake();
	interval_us = update_analysis(frame);
	quality = render_quality.quality;
	frame_started = g_get_monotonic_time();
	if (model)
		christmas_direct_gl_render(model, &analysis, quality);
	else
		christmas_placeholder_gl_render(&analysis, quality);
	finish_render_quality(g_get_monotonic_time() - frame_started,
			      interval_us);
}

static void title_changed(const gchar *title)
{
	if (model && mode != RENDER_CPU_PLACEHOLDER)
		christmas_direct_gl_title(title);
}

const XmmsVisClient *xmms_vis_client_info(void)
{
	static XmmsVisClient christmas = {
		.abi_version = XMMS_VIS_CLIENT_ABI_VERSION,
		.size = sizeof (christmas),
		.name = NULL,
		.description = NULL,
		.width = DEFAULT_WIDTH,
		.height = DEFAULT_HEIGHT,
		.refresh_ms = DEFAULT_REFRESH_MS,
		.wants = XMMS_VIS_CLIENT_WANT_FREQ,
		.pcm_channels = 1,
		.freq_channels = 1,
		.init = christmas_init,
		.cleanup = christmas_cleanup,
		.render = christmas_render,
		.render_gl = christmas_render_gl,
		.configure = santa_dj_show_configure,
		.about = santa_dj_show_about,
		.icon_path = NULL,
		.app_id = "santa-dj-visualization",
		.title_changed = title_changed,
	};

	christmas.name = _("Santa DJ Visualization");
	christmas.description = _("3D Santa DJ visualization");
	christmas.icon_path = icon_path();
	return &christmas;
}
