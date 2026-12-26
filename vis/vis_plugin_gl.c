/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "config.h"
#include "libxmms/trace.h"

#include "vis_plugin_gl.h"

#include <stdio.h>

gboolean vis_plugin_gl_context_is_gles(void)
{
	const gchar *version = (const gchar *) glGetString(GL_VERSION);

	return version && g_str_has_prefix(version, "OpenGL ES");
}

gboolean vis_plugin_gl_context_needs_core_glsl(void)
{
	const gchar *version = (const gchar *) glGetString(GL_VERSION);
	gint major = 0;
	gint minor = 0;

	if (!version || !g_ascii_isdigit(version[0]))
		return FALSE;
	if (sscanf(version, "%d.%d", &major, &minor) != 2)
		return FALSE;
	return major > 3 || (major == 3 && minor >= 2);
}

VisShaderPair vis_plugin_gl_select_shader(const VisShaderPair *gles,
					  const VisShaderPair *legacy,
					  const VisShaderPair *core)
{
	if (vis_plugin_gl_context_is_gles())
		return *gles;
	if (vis_plugin_gl_context_needs_core_glsl())
		return *core;
	return *legacy;
}

static GLuint compile_shader(GLenum type, const gchar *source,
			     const gchar *label)
{
	GLuint shader = glCreateShader(type);
	GLint ok = 0;

	glShaderSource(shader, 1, (const GLchar * const *) &source, NULL);
	glCompileShader(shader);
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (!ok)
	{
		GLchar log[512] = { 0 };

		glGetShaderInfoLog(shader, sizeof (log), NULL, log);
		g_warning("%s shader failed: %s", label, log);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

GLuint vis_plugin_gl_link_program(const VisShaderPair *sources,
				  const gchar *label)
{
	const gchar *name = label ? label : "vis host plugin";
	GLuint vertex_shader;
	GLuint fragment_shader;
	GLuint program;
	GLint ok = 0;

	if (!sources || !sources->vertex || !sources->fragment)
		return 0;
	gint64 started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	vertex_shader = compile_shader(GL_VERTEX_SHADER, sources->vertex,
				       name);
	fragment_shader = compile_shader(GL_FRAGMENT_SHADER,
					 sources->fragment, name);
	if (!vertex_shader || !fragment_shader)
	{
		if (vertex_shader)
			glDeleteShader(vertex_shader);
		if (fragment_shader)
			glDeleteShader(fragment_shader);
		return 0;
	}
	program = glCreateProgram();
	glAttachShader(program, vertex_shader);
	glAttachShader(program, fragment_shader);
	glLinkProgram(program);
	glDeleteShader(vertex_shader);
	glDeleteShader(fragment_shader);
	glGetProgramiv(program, GL_LINK_STATUS, &ok);
	if (!ok)
	{
		GLchar log[512] = { 0 };

		glGetProgramInfoLog(program, sizeof (log), NULL, log);
		g_warning("%s link failed: %s", name, log);
		glDeleteProgram(program);
		return 0;
	}
	xmms_trace_stage_waited("vis.gl.shader", started);
	return program;
}
