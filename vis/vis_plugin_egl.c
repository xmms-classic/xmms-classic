/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "config.h"

#include "vis_plugin_egl.h"

#include <EGL/eglext.h>
#include <GL/gl.h>
#include <string.h>

#ifdef HAVE_WAYLAND_CLIENT
#include <wayland-client.h>
#endif

static gboolean create_context(VisPluginEgl *egl, EGLDisplay candidate,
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
	egl->display = candidate;
	egl->config = config;
	egl->context = context;
	egl->surface = surface;
	return TRUE;
}

#ifdef HAVE_WAYLAND_CLIENT
static gboolean start_wayland_egl(VisPluginEgl *egl,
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
	    create_context(egl, candidate, width, height))
	{
		egl->wayland_connection = connection;
		return TRUE;
	}
	wl_display_disconnect(connection);
	return FALSE;
}
#endif

static gboolean start_egl(VisPluginEgl *egl, guint width, guint height)
{
	PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display;
	EGLDisplay candidate;

	get_platform_display = (PFNEGLGETPLATFORMDISPLAYEXTPROC)
		eglGetProcAddress("eglGetPlatformDisplayEXT");
#ifdef HAVE_WAYLAND_CLIENT
	if (start_wayland_egl(egl, get_platform_display, width, height))
		return TRUE;
#endif
#ifdef EGL_PLATFORM_SURFACELESS_MESA
	if (get_platform_display)
	{
		candidate = get_platform_display(EGL_PLATFORM_SURFACELESS_MESA,
						 EGL_DEFAULT_DISPLAY, NULL);
		if (candidate != EGL_NO_DISPLAY &&
		    create_context(egl, candidate, width, height))
			return TRUE;
	}
#else
	(void) get_platform_display;
#endif
	candidate = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	return candidate != EGL_NO_DISPLAY &&
	       create_context(egl, candidate, width, height);
}

gboolean vis_plugin_egl_start(VisPluginEgl *egl, guint width, guint height)
{
	guint8 *pixels;

	if (!egl || width == 0 || height == 0)
		return FALSE;
	memset(egl, 0, sizeof (*egl));
	egl->display = EGL_NO_DISPLAY;
	egl->context = EGL_NO_CONTEXT;
	egl->surface = EGL_NO_SURFACE;
	pixels = g_try_malloc((gsize) width * height * 4);
	if (!pixels)
		return FALSE;
	if (!start_egl(egl, width, height))
	{
		g_free(pixels);
		memset(egl, 0, sizeof (*egl));
		egl->display = EGL_NO_DISPLAY;
		egl->context = EGL_NO_CONTEXT;
		egl->surface = EGL_NO_SURFACE;
		return FALSE;
	}
	egl->width = width;
	egl->height = height;
	egl->pixels = pixels;
	glViewport(0, 0, (GLsizei) width, (GLsizei) height);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	return TRUE;
}

gboolean vis_plugin_egl_resize(VisPluginEgl *egl, guint width, guint height)
{
	EGLint surface_attrs[] = {
		EGL_WIDTH, (EGLint) width,
		EGL_HEIGHT, (EGLint) height,
		EGL_NONE
	};
	EGLSurface new_surface;
	guint8 *new_pixels;

	if (!egl || width == 0 || height == 0 ||
	    egl->display == EGL_NO_DISPLAY)
		return FALSE;
	if (width == egl->width && height == egl->height)
		return TRUE;
	new_pixels = g_try_malloc((gsize) width * height * 4);
	if (!new_pixels)
		return FALSE;
	new_surface = eglCreatePbufferSurface(egl->display, egl->config,
					      surface_attrs);
	if (new_surface == EGL_NO_SURFACE)
	{
		g_free(new_pixels);
		return FALSE;
	}
	if (!eglMakeCurrent(egl->display, new_surface, new_surface,
			    egl->context))
	{
		eglDestroySurface(egl->display, new_surface);
		g_free(new_pixels);
		return FALSE;
	}
	if (egl->surface != EGL_NO_SURFACE)
		eglDestroySurface(egl->display, egl->surface);
	g_free(egl->pixels);
	egl->pixels = new_pixels;
	egl->surface = new_surface;
	egl->width = width;
	egl->height = height;
	glViewport(0, 0, (GLsizei) width, (GLsizei) height);
	return TRUE;
}

gboolean vis_plugin_egl_read(VisPluginEgl *egl, gboolean flip_vertical)
{
	guint row;

	if (!egl || egl->display == EGL_NO_DISPLAY || !egl->pixels)
		return FALSE;
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, (GLsizei) egl->width, (GLsizei) egl->height,
		     GL_RGBA, GL_UNSIGNED_BYTE, egl->pixels);
	if (!flip_vertical)
		return TRUE;
	for (row = 0; row < egl->height / 2; row++)
	{
		guint8 *top = egl->pixels +
			(gsize) row * egl->width * 4;
		guint8 *bottom = egl->pixels +
			(gsize) (egl->height - 1 - row) * egl->width * 4;
		guint column;

		for (column = 0; column < egl->width; column++)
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

void vis_plugin_egl_stop(VisPluginEgl *egl)
{
	if (!egl)
		return;
	if (egl->display != EGL_NO_DISPLAY)
	{
		eglMakeCurrent(egl->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
			       EGL_NO_CONTEXT);
		if (egl->surface != EGL_NO_SURFACE)
			eglDestroySurface(egl->display, egl->surface);
		if (egl->context != EGL_NO_CONTEXT)
			eglDestroyContext(egl->display, egl->context);
		eglTerminate(egl->display);
	}
#ifdef HAVE_WAYLAND_CLIENT
	if (egl->wayland_connection)
		wl_display_disconnect(egl->wayland_connection);
#endif
	g_free(egl->pixels);
	memset(egl, 0, sizeof (*egl));
	egl->display = EGL_NO_DISPLAY;
	egl->context = EGL_NO_CONTEXT;
	egl->surface = EGL_NO_SURFACE;
}
