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

#define NUM_BANDS 16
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
static GLfloat heights[NUM_BANDS][NUM_BANDS];
static GLfloat x_angle = 20.0f, x_speed = 0.0f;
static GLfloat y_angle = 45.0f, y_speed = 0.5f;
static GLfloat z_angle = 0.0f, z_speed = 0.0f;
static gint64 last_render;
static gboolean present_warned;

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

static void draw_rectangle(GLfloat x1, GLfloat y1, GLfloat z1, GLfloat x2,
			   GLfloat y2, GLfloat z2)
{
	if (y1 == y2)
	{
		glVertex3f(x1, y1, z1);
		glVertex3f(x2, y1, z1);
		glVertex3f(x2, y2, z2);

		glVertex3f(x2, y2, z2);
		glVertex3f(x1, y2, z2);
		glVertex3f(x1, y1, z1);
	}
	else
	{
		glVertex3f(x1, y1, z1);
		glVertex3f(x2, y1, z2);
		glVertex3f(x2, y2, z2);

		glVertex3f(x2, y2, z2);
		glVertex3f(x1, y2, z1);
		glVertex3f(x1, y1, z1);
	}
}

static void draw_bar(GLfloat x_offset, GLfloat z_offset, GLfloat bar_height,
		     GLfloat red, GLfloat green, GLfloat blue)
{
	GLfloat bar_width = 0.1;

	glColor3f(red, green, blue);
	draw_rectangle(x_offset, bar_height, z_offset, x_offset + bar_width,
		       bar_height, z_offset + 0.1);
	draw_rectangle(x_offset, 0, z_offset, x_offset + bar_width, 0,
		       z_offset + 0.1);

	glColor3f(0.5 * red, 0.5 * green, 0.5 * blue);
	draw_rectangle(x_offset, 0.0, z_offset + 0.1, x_offset + bar_width,
		       bar_height, z_offset + 0.1);
	draw_rectangle(x_offset, 0.0, z_offset, x_offset + bar_width,
		       bar_height, z_offset);

	glColor3f(0.25 * red, 0.25 * green, 0.25 * blue);
	draw_rectangle(x_offset, 0.0, z_offset, x_offset, bar_height,
		       z_offset + 0.1);
	draw_rectangle(x_offset + bar_width, 0.0, z_offset,
		       x_offset + bar_width, bar_height, z_offset + 0.1);
}

static void draw_bars(void)
{
	gint x, y;
	GLfloat x_offset, z_offset, red_base, blue_base;

	glPushMatrix();
	glTranslatef(0.0, -0.5, -5.0);
	glRotatef(x_angle, 1.0, 0.0, 0.0);
	glRotatef(y_angle, 0.0, 1.0, 0.0);
	glRotatef(z_angle, 0.0, 0.0, 1.0);

	glBegin(GL_TRIANGLES);
	for (y = 0; y < NUM_BANDS; y++)
	{
		z_offset = -1.6 + ((15 - y) * 0.2);
		blue_base = y * (1.0 / 15);
		red_base = 1.0 - blue_base;
		for (x = 0; x < NUM_BANDS; x++)
		{
			x_offset = -1.6 + (x * 0.2);
			draw_bar(x_offset, z_offset, heights[y][x],
				 red_base - (x * (red_base / 15.0)),
				 x * (1.0 / 15), blue_base);
		}
	}
	glEnd();

	glPopMatrix();
}

static void advance_angles(double seconds)
{
	GLfloat frames = seconds * FRAMES_PER_SECOND;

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
	GLfloat scale = 1.0f / logf(256.0f);
	gint row, band, bin, peak;
	GLfloat height;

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

static void flip_rows(guint8 *buffer, guint width, guint height)
{
	guint stride = width * 4;
	guint8 *row = g_malloc(stride);
	guint y;

	for (y = 0; y < height / 2; y++)
	{
		guint8 *top = buffer + y * stride;
		guint8 *bottom = buffer + (height - 1 - y) * stride;

		memcpy(row, top, stride);
		memcpy(top, bottom, stride);
		memcpy(bottom, row, stride);
	}
	g_free(row);
}

static gboolean spectrum_init(XmmsVisClientHost *client_host)
{
	if (!client_host || !client_host->present_rgba)
		return FALSE;
	host = client_host;
	width = client_host->width ? client_host->width : DEFAULT_WIDTH;
	height = client_host->height ? client_host->height : DEFAULT_HEIGHT;
	pixels = g_malloc((gsize) width * height * 4);
	if (!start_egl())
	{
		g_free(pixels);
		pixels = NULL;
		host = NULL;
		return FALSE;
	}
	configure_gl();
	memset(heights, 0, sizeof (heights));
	last_render = g_get_monotonic_time();
	present_warned = FALSE;
	return TRUE;
}

static void spectrum_cleanup(void)
{
	stop_egl();
	g_free(pixels);
	pixels = NULL;
	host = NULL;
}

static void spectrum_render(const XmmsVisClientFrame *frame)
{
	gboolean valid;
	gint64 now;
	double seconds;
	guint stride;

	if (!host || !pixels || display == EGL_NO_DISPLAY)
		return;
	resize_to_window();
	valid = frame && (frame->flags & XMMS_VIS_CLIENT_FRAME_VALID);
	now = g_get_monotonic_time();
	seconds = (now - last_render) / 1000000.0;
	last_render = now;
	if (seconds > MAX_FRAME_SECONDS)
		seconds = MAX_FRAME_SECONDS;
	advance_angles(seconds);
	if (valid && frame->freq[0] && frame->freq_bins)
		update_bands(frame->freq[0], frame->freq_bins);

	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (valid)
		draw_bars();

	stride = width * 4;
	glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	flip_rows(pixels, width, height);
	if (!host->present_rgba(host->user_data, pixels, width, height, stride) &&
	    !present_warned)
	{
		g_warning("xmms-vis rejected a visualization frame");
		present_warned = TRUE;
	}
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
	};

	spectrum.name = _("OpenGL Spectrum analyzer");
	spectrum.description = _("Rotating OpenGL spectrum bars");
	return &spectrum;
}
