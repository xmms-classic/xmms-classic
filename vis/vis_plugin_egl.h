/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef VIS_PLUGIN_EGL_H
#define VIS_PLUGIN_EGL_H

#include <EGL/egl.h>
#include <glib.h>

typedef struct
{
	EGLDisplay display;
	EGLContext context;
	EGLSurface surface;
	EGLConfig config;
	gpointer wayland_connection;
	guint width;
	guint height;
	guint8 *pixels;
} VisPluginEgl;

gboolean vis_plugin_egl_start(VisPluginEgl *egl, guint width, guint height);
gboolean vis_plugin_egl_resize(VisPluginEgl *egl, guint width, guint height);
gboolean vis_plugin_egl_read(VisPluginEgl *egl, gboolean flip_vertical);
void vis_plugin_egl_stop(VisPluginEgl *egl);

#endif
