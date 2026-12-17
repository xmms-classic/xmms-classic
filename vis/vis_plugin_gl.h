/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef VIS_PLUGIN_GL_H
#define VIS_PLUGIN_GL_H

#include <epoxy/gl.h>
#include <glib.h>

typedef struct
{
	const gchar *vertex;
	const gchar *fragment;
} VisShaderPair;

gboolean vis_plugin_gl_context_is_gles(void);
gboolean vis_plugin_gl_context_needs_core_glsl(void);
VisShaderPair vis_plugin_gl_select_shader(const VisShaderPair *gles,
					  const VisShaderPair *legacy,
					  const VisShaderPair *core);
GLuint vis_plugin_gl_link_program(const VisShaderPair *sources,
				  const gchar *label);

#endif
