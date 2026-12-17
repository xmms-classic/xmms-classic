/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "config.h"

#include <string.h>

#include "libxmms/visclient.h"
#include "libxmms/xmms_paths.h"
#include "xmms/i18n.h"
#include "audio_analysis.h"
#include "direct_gl.h"
#include "gltf_loader.h"

#define DEFAULT_WIDTH 960
#define DEFAULT_HEIGHT 720
#define DEFAULT_REFRESH_MS 16

static XmmsVisClientHost *host;
static ChristmasModel *model;
static ChristmasAudioAnalysis analysis;
static gint64 last_render;

static gchar *model_path(void)
{
	return g_build_filename(XMMS_DATA_DIR, "christmas_tree",
				"christmas_tree.glb", NULL);
}

static gboolean christmas_init(XmmsVisClientHost *client_host)
{
	GError *error = NULL;
	gchar *path;

	if (!client_host || !client_host->present_rgba)
		return FALSE;
	host = client_host;
	christmas_audio_analysis_init(&analysis);
	last_render = g_get_monotonic_time();
	path = model_path();
	model = christmas_model_load(path, &error);
	if (!model)
	{
		g_warning("Christmas Tree: %s", error->message);
		g_error_free(error);
	}
	g_free(path);
	return TRUE;
}

static void christmas_cleanup(void)
{
	if (host &&
	    host->size >= G_STRUCT_OFFSET(XmmsVisClientHost,
					    make_gl_current) +
			    sizeof (host->make_gl_current) &&
	    host->make_gl_current &&
	    host->make_gl_current(host->user_data))
		christmas_direct_gl_cleanup();
	christmas_model_free(model);
	model = NULL;
	host = NULL;
	christmas_audio_analysis_init(&analysis);
}

static void christmas_render(const XmmsVisClientFrame *frame)
{
	(void) frame;
}

static void christmas_render_gl(const XmmsVisClientFrame *frame)
{
	gboolean valid;
	gint64 now;
	gdouble seconds;

	if (!host || !model)
		return;
	now = g_get_monotonic_time();
	seconds = (now - last_render) / 1000000.0;
	last_render = now;
	valid = frame &&
		(frame->flags & XMMS_VIS_CLIENT_FRAME_VALID) &&
		frame->freq[0] && frame->freq_bins;
	christmas_audio_analysis_update(&analysis,
					valid ? frame->freq[0] : NULL,
					valid ? frame->freq_bins : 0,
					valid, seconds);
	christmas_direct_gl_render(model, &analysis);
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
	};

	christmas.name = _("Christmas Tree");
	christmas.description = _("3D Christmas tree visualization");
	return &christmas;
}
