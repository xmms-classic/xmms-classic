/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "config.h"

#include "offscreen_gl.h"

#include <EGL/eglext.h>
#include <GL/gl.h>
#include <string.h>

#ifdef HAVE_WAYLAND_CLIENT
#include <wayland-client.h>
#endif

static gboolean create_context(ChristmasOffscreenGl *gl, EGLDisplay candidate,
			       guint width, guint height)
{
	EGLint major;
	EGLint minor;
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
	EGLConfig config;
	EGLContext context;
	EGLSurface surface;

	if (!eglInitialize(candidate, &major, &minor))
		return FALSE;
	if (!eglChooseConfig(candidate, config_attrs, &config, 1,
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
	context = eglCreateContext(candidate, config, EGL_NO_CONTEXT, NULL);
	if (context == EGL_NO_CONTEXT)
	{
		eglTerminate(candidate);
		return FALSE;
	}
	surface = eglCreatePbufferSurface(candidate, config, surface_attrs);
	if (surface == EGL_NO_SURFACE)
	{
		eglDestroyContext(candidate, context);
		eglTerminate(candidate);
		return FALSE;
	}
	if (!eglMakeCurrent(candidate, surface, surface, context))
	{
		eglDestroySurface(candidate, surface);
		eglDestroyContext(candidate, context);
		eglTerminate(candidate);
		return FALSE;
	}
	gl->display = candidate;
	gl->config = config;
	gl->context = context;
	gl->surface = surface;
	return TRUE;
}

#ifdef HAVE_WAYLAND_CLIENT
static gboolean start_wayland_egl(ChristmasOffscreenGl *gl,
				  PFNEGLGETPLATFORMDISPLAYEXTPROC
					  get_platform_display,
				  guint width, guint height)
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
	if (candidate != EGL_NO_DISPLAY &&
	    create_context(gl, candidate, width, height))
	{
		gl->wayland_connection = connection;
		return TRUE;
	}
	wl_display_disconnect(connection);
	return FALSE;
}
#endif

static gboolean start_egl(ChristmasOffscreenGl *gl, guint width, guint height)
{
	PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display;
	EGLDisplay candidate;

	get_platform_display = (PFNEGLGETPLATFORMDISPLAYEXTPROC)
		eglGetProcAddress("eglGetPlatformDisplayEXT");
#ifdef HAVE_WAYLAND_CLIENT
	if (start_wayland_egl(gl, get_platform_display, width, height))
		return TRUE;
#endif
#ifdef EGL_PLATFORM_SURFACELESS_MESA
	if (get_platform_display)
	{
		candidate = get_platform_display(EGL_PLATFORM_SURFACELESS_MESA,
						 EGL_DEFAULT_DISPLAY, NULL);
		if (candidate != EGL_NO_DISPLAY &&
		    create_context(gl, candidate, width, height))
			return TRUE;
	}
#else
	(void) get_platform_display;
#endif
	candidate = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	return candidate != EGL_NO_DISPLAY &&
	       create_context(gl, candidate, width, height);
}

gboolean christmas_offscreen_gl_start(ChristmasOffscreenGl *gl,
				      guint width, guint height)
{
	guint8 *pixels;

	if (!gl || width == 0 || height == 0)
		return FALSE;
	memset(gl, 0, sizeof (*gl));
	gl->display = EGL_NO_DISPLAY;
	gl->context = EGL_NO_CONTEXT;
	gl->surface = EGL_NO_SURFACE;
	pixels = g_try_malloc((gsize) width * height * 4);
	if (!pixels)
		return FALSE;
	if (!start_egl(gl, width, height))
	{
		g_free(pixels);
		memset(gl, 0, sizeof (*gl));
		gl->display = EGL_NO_DISPLAY;
		gl->context = EGL_NO_CONTEXT;
		gl->surface = EGL_NO_SURFACE;
		return FALSE;
	}
	gl->width = width;
	gl->height = height;
	gl->pixels = pixels;
	glViewport(0, 0, (GLsizei) width, (GLsizei) height);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	return TRUE;
}

gboolean christmas_offscreen_gl_resize(ChristmasOffscreenGl *gl,
				       guint width, guint height)
{
	EGLint surface_attrs[] = {
		EGL_WIDTH, (EGLint) width,
		EGL_HEIGHT, (EGLint) height,
		EGL_NONE
	};
	EGLSurface new_surface;
	guint8 *new_pixels;

	if (!gl || width == 0 || height == 0 ||
	    gl->display == EGL_NO_DISPLAY)
		return FALSE;
	if (width == gl->width && height == gl->height)
		return TRUE;
	new_pixels = g_try_malloc((gsize) width * height * 4);
	if (!new_pixels)
		return FALSE;
	new_surface = eglCreatePbufferSurface(gl->display, gl->config,
					      surface_attrs);
	if (new_surface == EGL_NO_SURFACE)
	{
		g_free(new_pixels);
		return FALSE;
	}
	if (!eglMakeCurrent(gl->display, new_surface, new_surface,
			    gl->context))
	{
		eglDestroySurface(gl->display, new_surface);
		g_free(new_pixels);
		return FALSE;
	}
	if (gl->surface != EGL_NO_SURFACE)
		eglDestroySurface(gl->display, gl->surface);
	g_free(gl->pixels);
	gl->pixels = new_pixels;
	gl->surface = new_surface;
	gl->width = width;
	gl->height = height;
	glViewport(0, 0, (GLsizei) width, (GLsizei) height);
	return TRUE;
}

gboolean christmas_offscreen_gl_read(ChristmasOffscreenGl *gl,
				     gboolean flip_vertical)
{
	guint row;

	if (!gl || gl->display == EGL_NO_DISPLAY || !gl->pixels)
		return FALSE;
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, (GLsizei) gl->width, (GLsizei) gl->height,
		     GL_RGBA, GL_UNSIGNED_BYTE, gl->pixels);
	if (!flip_vertical)
		return TRUE;
	for (row = 0; row < gl->height / 2; row++)
	{
		guint8 *top = gl->pixels +
			(gsize) row * gl->width * 4;
		guint8 *bottom = gl->pixels +
			(gsize) (gl->height - 1 - row) * gl->width * 4;
		guint column;

		for (column = 0; column < gl->width; column++)
		{
			guint8 *a = top + column * 4;
			guint8 *b = bottom + column * 4;
			guint8 r = a[0];
			guint8 g = a[1];
			guint8 bl = a[2];
			guint8 alpha = a[3];

			a[0] = b[0];
			a[1] = b[1];
			a[2] = b[2];
			a[3] = b[3];
			b[0] = r;
			b[1] = g;
			b[2] = bl;
			b[3] = alpha;
		}
	}
	return TRUE;
}

void christmas_offscreen_gl_stop(ChristmasOffscreenGl *gl)
{
	if (!gl)
		return;
	if (gl->display != EGL_NO_DISPLAY)
	{
		eglMakeCurrent(gl->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
			       EGL_NO_CONTEXT);
		if (gl->surface != EGL_NO_SURFACE)
			eglDestroySurface(gl->display, gl->surface);
		if (gl->context != EGL_NO_CONTEXT)
			eglDestroyContext(gl->display, gl->context);
		eglTerminate(gl->display);
	}
#ifdef HAVE_WAYLAND_CLIENT
	if (gl->wayland_connection)
		wl_display_disconnect(gl->wayland_connection);
#endif
	g_free(gl->pixels);
	memset(gl, 0, sizeof (*gl));
	gl->display = EGL_NO_DISPLAY;
	gl->context = EGL_NO_CONTEXT;
	gl->surface = EGL_NO_SURFACE;
}
