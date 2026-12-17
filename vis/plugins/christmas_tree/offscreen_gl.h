/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_OFFSCREEN_GL_H
#define CHRISTMAS_TREE_OFFSCREEN_GL_H

#include <EGL/egl.h>
#include <glib.h>

#ifdef HAVE_WAYLAND_CLIENT
struct wl_display;
#endif

typedef struct
{
	EGLDisplay display;
	EGLContext context;
	EGLSurface surface;
	EGLConfig config;
#ifdef HAVE_WAYLAND_CLIENT
	struct wl_display *wayland_connection;
#endif
	guint width;
	guint height;
	guint8 *pixels;
} ChristmasOffscreenGl;

gboolean christmas_offscreen_gl_start(ChristmasOffscreenGl *gl,
				      guint width, guint height);
gboolean christmas_offscreen_gl_resize(ChristmasOffscreenGl *gl,
				       guint width, guint height);
gboolean christmas_offscreen_gl_read(ChristmasOffscreenGl *gl,
				     gboolean flip_vertical);
void christmas_offscreen_gl_stop(ChristmasOffscreenGl *gl);

#endif
