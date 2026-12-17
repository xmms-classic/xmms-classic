/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include "config.h"

#include <GL/gl.h>
#include <math.h>
#include <string.h>

#include "libxmms/visclient.h"
#include "xmms/i18n.h"
#include "bars.h"
#include "direct_gl.h"
#include "vis_plugin_egl.h"

#define NUM_BANDS BARS_NUM_BANDS
#define DEFAULT_WIDTH 640
#define DEFAULT_HEIGHT 480
#define DEFAULT_REFRESH_MS 33
#define MAX_FRAME_SECONDS 0.25
#define FRAMES_PER_SECOND 60.0f
#define MAX_RENDER_WIDTH 1280
#define MAX_RENDER_HEIGHT 960

static XmmsVisClientHost *host;
static VisPluginEgl egl;
static gfloat heights[NUM_BANDS][NUM_BANDS];
static gfloat x_angle = 20.0f, x_speed = 0.0f;
static gfloat y_angle = 45.0f, y_speed = 0.5f;
static gfloat z_angle = 0.0f, z_speed = 0.0f;
static gint64 last_render;
static gboolean present_warned;
static gboolean use_gl;
static gfloat fallback_vertices[BARS_DATA_FLOATS];

static void configure_gl(void)
{
	glViewport(0, 0, egl.width, egl.height);
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glFrustum(-1, 1, -1, 1, 1.5, 10);
	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
	glScalef(1.0f, -1.0f, 1.0f);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
}

static void resize_to_window(void)
{
	guint target_width = egl.width;
	guint target_height = egl.height;

	if (host->size < G_STRUCT_OFFSET(XmmsVisClientHost, get_size) +
			  sizeof (host->get_size) || !host->get_size)
		return;
	host->get_size(host->user_data, &target_width, &target_height);
	if (target_width > MAX_RENDER_WIDTH)
		target_width = MAX_RENDER_WIDTH;
	if (target_height > MAX_RENDER_HEIGHT)
		target_height = MAX_RENDER_HEIGHT;
	if (target_width != egl.width || target_height != egl.height)
		vis_plugin_egl_resize(&egl, target_width, target_height);
}

static void draw_bars(void)
{
	glPushMatrix();
	glTranslatef(0.0, -0.5, -5.0);
	glRotatef(x_angle, 1.0, 0.0, 0.0);
	glRotatef(y_angle, 0.0, 1.0, 0.0);
	glRotatef(z_angle, 0.0, 0.0, 1.0);
	bars_build(heights, fallback_vertices);
	glEnableClientState(GL_VERTEX_ARRAY);
	glEnableClientState(GL_COLOR_ARRAY);
	glVertexPointer(3, GL_FLOAT, BARS_FLOATS_PER_VERTEX * sizeof (gfloat),
			fallback_vertices);
	glColorPointer(3, GL_FLOAT, BARS_FLOATS_PER_VERTEX * sizeof (gfloat),
		       fallback_vertices + 3);
	glDrawArrays(GL_TRIANGLES, 0, BARS_VERTEX_COUNT);
	glDisableClientState(GL_COLOR_ARRAY);
	glDisableClientState(GL_VERTEX_ARRAY);
	glPopMatrix();
}

static void advance_angles(double seconds)
{
	gfloat frames = seconds * FRAMES_PER_SECOND;

	x_angle = fmodf(x_angle + x_speed * frames, 360.0f);
	y_angle = fmodf(y_angle + y_speed * frames, 360.0f);
	z_angle = fmodf(z_angle + z_speed * frames, 360.0f);
}

static void update_bands(const gint16 *data, guint bins)
{
	static const gint xscale[NUM_BANDS + 1] = {
		0, 1, 2, 3, 5, 7, 10, 14, 20, 28, 40, 54, 74, 101, 137, 187,
		255
	};
	gfloat scale = 1.0f / logf(256.0f);
	gint row, band, bin, peak;
	gfloat height;

	for (row = NUM_BANDS - 1; row > 0; row--)
		for (band = 0; band < NUM_BANDS; band++)
			heights[row][band] = heights[row - 1][band];

	for (band = 0; band < NUM_BANDS; band++)
	{
		peak = 0;
		for (bin = xscale[band];
		     bin < xscale[band + 1] && (guint) bin < bins; bin++)
		{
			if (data[bin] > peak)
				peak = data[bin];
		}
		peak >>= 7;
		height = peak > 0 ? logf(peak) * scale : 0.0f;
		heights[0][band] = height;
	}
}

static gboolean spectrum_init(XmmsVisClientHost *client_host)
{
	if (!client_host || !client_host->present_rgba)
		return FALSE;
	host = client_host;
	use_gl = client_host->size >=
			G_STRUCT_OFFSET(XmmsVisClientHost, gl_available) +
				sizeof (client_host->gl_available) &&
		client_host->gl_available;
	memset(heights, 0, sizeof (heights));
	last_render = g_get_monotonic_time();
	present_warned = FALSE;
	if (use_gl)
		return TRUE;
	{
		guint width = client_host->width ? client_host->width :
						   DEFAULT_WIDTH;
		guint height = client_host->height ? client_host->height :
						     DEFAULT_HEIGHT;

		if (!vis_plugin_egl_start(&egl, width, height))
		{
			host = NULL;
			use_gl = FALSE;
			return FALSE;
		}
	}
	configure_gl();
	return TRUE;
}

static void spectrum_cleanup(void)
{
	if (use_gl)
	{
		if (host &&
		    host->size >=
			    G_STRUCT_OFFSET(XmmsVisClientHost,
					    make_gl_current) +
				    sizeof (host->make_gl_current) &&
		    host->make_gl_current &&
		    host->make_gl_current(host->user_data))
			direct_gl_cleanup();
	}
	else
		vis_plugin_egl_stop(&egl);
	host = NULL;
	use_gl = FALSE;
}

static gboolean update_frame(const XmmsVisClientFrame *frame)
{
	gboolean valid = frame &&
		(frame->flags & XMMS_VIS_CLIENT_FRAME_VALID);
	gint64 now = g_get_monotonic_time();
	double seconds = (now - last_render) / 1000000.0;

	last_render = now;
	if (seconds > MAX_FRAME_SECONDS)
		seconds = MAX_FRAME_SECONDS;
	advance_angles(seconds);
	if (valid && frame->freq[0] && frame->freq_bins)
		update_bands(frame->freq[0], frame->freq_bins);
	return valid;
}

static void spectrum_render(const XmmsVisClientFrame *frame)
{
	gboolean valid;
	guint stride;

	if (!host || !egl.pixels || egl.display == EGL_NO_DISPLAY)
		return;
	resize_to_window();
	valid = update_frame(frame);
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (valid)
		draw_bars();
	if (!vis_plugin_egl_read(&egl, FALSE))
		return;
	stride = egl.width * 4;
	if (!host->present_rgba(host->user_data, egl.pixels, egl.width,
				egl.height, stride) &&
	    !present_warned)
	{
		g_warning("xmms-vis rejected a visualization frame");
		present_warned = TRUE;
	}
}

static void spectrum_render_gl(const XmmsVisClientFrame *frame)
{
	gboolean valid;

	if (!host || !use_gl)
		return;
	valid = update_frame(frame);
	direct_gl_render(heights, x_angle, y_angle, z_angle, valid);
}

const XmmsVisClient *xmms_vis_client_info(void)
{
	static XmmsVisClient spectrum = {
		.abi_version = XMMS_VIS_CLIENT_ABI_VERSION,
		.size = sizeof (spectrum),
		.name = NULL,
		.description = NULL,
		.width = DEFAULT_WIDTH,
		.height = DEFAULT_HEIGHT,
		.refresh_ms = DEFAULT_REFRESH_MS,
		.wants = XMMS_VIS_CLIENT_WANT_FREQ,
		.pcm_channels = 1,
		.freq_channels = 1,
		.init = spectrum_init,
		.cleanup = spectrum_cleanup,
		.render = spectrum_render,
		.render_gl = spectrum_render_gl,
	};

	spectrum.name = _("OpenGL Spectrum analyzer");
	spectrum.description = _("Rotating OpenGL spectrum bars");
	return &spectrum;
}
