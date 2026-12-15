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

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <math.h>
#include <string.h>
#ifdef HAVE_WAYLAND_CLIENT
#include <wayland-client.h>
#endif

#include "libxmms/visclient.h"
#include "xmms/i18n.h"
#include "bars.h"
#include "direct_gl.h"

#define NUM_BANDS BARS_NUM_BANDS
#define DEFAULT_WIDTH 640
#define DEFAULT_HEIGHT 480
#define DEFAULT_REFRESH_MS 33
#define MAX_FRAME_SECONDS 0.25
#define FRAMES_PER_SECOND 60.0f
#define MAX_RENDER_WIDTH 1280
#define MAX_RENDER_HEIGHT 960

static XmmsVisClientHost *host;
static EGLDisplay display = EGL_NO_DISPLAY;
static EGLContext context = EGL_NO_CONTEXT;
static EGLSurface surface = EGL_NO_SURFACE;
static EGLConfig config;
#ifdef HAVE_WAYLAND_CLIENT
static struct wl_display *wayland_connection;
#endif
static guint width;
static guint height;
static guint8 *pixels;
static gfloat heights[NUM_BANDS][NUM_BANDS];
static gfloat x_angle = 20.0f, x_speed = 0.0f;
static gfloat y_angle = 45.0f, y_speed = 0.5f;
static gfloat z_angle = 0.0f, z_speed = 0.0f;
static gint64 last_render;
static gboolean present_warned;
static gboolean use_gl;
static gfloat fallback_vertices[BARS_DATA_FLOATS];

static void stop_egl(void);

static gboolean create_context(EGLDisplay candidate)
{
	EGLint major, minor;
	EGLint config_count = 0;
	EGLint config_attrs[] = {
		EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
		EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
		EGL_RED_SIZE, 8,
		EGL_GREEN_SIZE, 8,
		EGL_BLUE_SIZE, 8,
		EGL_ALPHA_SIZE, 8,
		EGL_DEPTH_SIZE, 16,
		EGL_NONE
	};
	EGLint surface_attrs[] = {
		EGL_WIDTH, (EGLint) width,
		EGL_HEIGHT, (EGLint) height,
		EGL_NONE
	};
	EGLContext new_context;
	EGLSurface new_surface;
	EGLConfig new_config;

	if (!eglInitialize(candidate, &major, &minor))
		return FALSE;
	if (!eglChooseConfig(candidate, config_attrs, &new_config, 1,
			     &config_count) || config_count < 1)
	{
		eglTerminate(candidate);
		return FALSE;
	}
	if (!eglBindAPI(EGL_OPENGL_API))
	{
		eglTerminate(candidate);
		return FALSE;
	}
	new_context = eglCreateContext(candidate, new_config, EGL_NO_CONTEXT,
				       NULL);
	if (new_context == EGL_NO_CONTEXT)
	{
		eglTerminate(candidate);
		return FALSE;
	}
	new_surface = eglCreatePbufferSurface(candidate, new_config,
					      surface_attrs);
	if (new_surface == EGL_NO_SURFACE)
	{
		eglDestroyContext(candidate, new_context);
		eglTerminate(candidate);
		return FALSE;
	}
	if (!eglMakeCurrent(candidate, new_surface, new_surface, new_context))
	{
		eglDestroySurface(candidate, new_surface);
		eglDestroyContext(candidate, new_context);
		eglTerminate(candidate);
		return FALSE;
	}
	display = candidate;
	config = new_config;
	context = new_context;
	surface = new_surface;
	return TRUE;
}

#ifdef HAVE_WAYLAND_CLIENT
static gboolean start_wayland_egl(
	PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display)
{
	struct wl_display *connection;
	EGLDisplay candidate = EGL_NO_DISPLAY;

	if (!get_platform_display || !g_getenv("WAYLAND_DISPLAY"))
		return FALSE;
	connection = wl_display_connect(NULL);
	if (!connection)
		return FALSE;
#ifdef EGL_PLATFORM_WAYLAND_KHR
	candidate = get_platform_display(EGL_PLATFORM_WAYLAND_KHR, connection,
					 NULL);
#endif
	if (candidate != EGL_NO_DISPLAY && create_context(candidate))
	{
		wayland_connection = connection;
		return TRUE;
	}
	wl_display_disconnect(connection);
	return FALSE;
}
#endif

static gboolean start_egl(void)
{
	PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display;
	EGLDisplay candidate;

	get_platform_display = (PFNEGLGETPLATFORMDISPLAYEXTPROC)
		eglGetProcAddress("eglGetPlatformDisplayEXT");
#ifdef HAVE_WAYLAND_CLIENT
	if (start_wayland_egl(get_platform_display))
		return TRUE;
#endif
#ifdef EGL_PLATFORM_SURFACELESS_MESA
	if (get_platform_display)
	{
		candidate = get_platform_display(EGL_PLATFORM_SURFACELESS_MESA,
						 EGL_DEFAULT_DISPLAY, NULL);
		if (candidate != EGL_NO_DISPLAY && create_context(candidate))
			return TRUE;
	}
#else
	(void) get_platform_display;
#endif
	candidate = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	return candidate != EGL_NO_DISPLAY && create_context(candidate);
}

static void stop_egl(void)
{
	if (display == EGL_NO_DISPLAY)
		return;
	eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE,
		       EGL_NO_CONTEXT);
	if (surface != EGL_NO_SURFACE)
		eglDestroySurface(display, surface);
	if (context != EGL_NO_CONTEXT)
		eglDestroyContext(display, context);
	eglTerminate(display);
	display = EGL_NO_DISPLAY;
	context = EGL_NO_CONTEXT;
	surface = EGL_NO_SURFACE;
#ifdef HAVE_WAYLAND_CLIENT
	if (wayland_connection)
	{
		wl_display_disconnect(wayland_connection);
		wayland_connection = NULL;
	}
#endif
}

static void configure_gl(void)
{
	glViewport(0, 0, width, height);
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

static gboolean resize_surface(guint new_width, guint new_height)
{
	EGLint surface_attrs[] = {
		EGL_WIDTH, (EGLint) new_width,
		EGL_HEIGHT, (EGLint) new_height,
		EGL_NONE
	};
	EGLSurface new_surface;
	guint8 *new_pixels;

	if (new_width == 0 || new_height == 0 || display == EGL_NO_DISPLAY)
		return FALSE;
	new_pixels = g_try_malloc((gsize) new_width * new_height * 4);
	if (!new_pixels)
		return FALSE;
	new_surface = eglCreatePbufferSurface(display, config, surface_attrs);
	if (new_surface == EGL_NO_SURFACE)
	{
		g_free(new_pixels);
		return FALSE;
	}
	if (!eglMakeCurrent(display, new_surface, new_surface, context))
	{
		eglDestroySurface(display, new_surface);
		g_free(new_pixels);
		return FALSE;
	}
	if (surface != EGL_NO_SURFACE)
		eglDestroySurface(display, surface);
	g_free(pixels);
	pixels = new_pixels;
	surface = new_surface;
	width = new_width;
	height = new_height;
	glViewport(0, 0, width, height);
	return TRUE;
}

static void resize_to_window(void)
{
	guint target_width = width;
	guint target_height = height;

	if (host->size < G_STRUCT_OFFSET(XmmsVisClientHost, get_size) +
			  sizeof (host->get_size) || !host->get_size)
		return;
	host->get_size(host->user_data, &target_width, &target_height);
	if (target_width > MAX_RENDER_WIDTH)
		target_width = MAX_RENDER_WIDTH;
	if (target_height > MAX_RENDER_HEIGHT)
		target_height = MAX_RENDER_HEIGHT;
	if (target_width != width || target_height != height)
		resize_surface(target_width, target_height);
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
	width = client_host->width ? client_host->width : DEFAULT_WIDTH;
	height = client_host->height ? client_host->height : DEFAULT_HEIGHT;
	pixels = g_malloc((gsize) width * height * 4);
	if (!start_egl())
	{
		g_free(pixels);
		pixels = NULL;
		host = NULL;
		use_gl = FALSE;
		return FALSE;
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
	{
		stop_egl();
		g_free(pixels);
		pixels = NULL;
	}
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

	if (!host || !pixels || display == EGL_NO_DISPLAY)
		return;
	resize_to_window();
	valid = update_frame(frame);
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (valid)
		draw_bars();
	stride = width * 4;
	glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	if (!host->present_rgba(host->user_data, pixels, width, height, stride) &&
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
