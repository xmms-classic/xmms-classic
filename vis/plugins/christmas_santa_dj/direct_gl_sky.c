/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "direct_gl_sky.h"

#include <epoxy/gl.h>
#include <stdint.h>

#include "shaders.h"
#include "vis_plugin_gl.h"

static GLuint sky_program;
static GLint sky_clock_location;
static GLint sky_aspect_location;
static GLint sky_position_location;
static GLuint sky_vbo;
static GLuint sky_vao;
static gboolean sky_use_vao;

gboolean christmas_direct_gl_sky_init(gboolean use_vao)
{
	ShaderPair sources = christmas_sky_shader_sources();
	static const gfloat vertices[] = {
		-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f
	};

	sky_program = vis_plugin_gl_link_program(&sources, "Santa DJ");
	if (!sky_program)
		return FALSE;
	sky_clock_location = glGetUniformLocation(sky_program,
						  "clock_phase");
	sky_aspect_location = glGetUniformLocation(sky_program, "aspect");
	sky_position_location =
		glGetAttribLocation(sky_program, "position");
	glGenBuffers(1, &sky_vbo);
	glBindBuffer(GL_ARRAY_BUFFER, sky_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof (vertices), vertices,
		     GL_STATIC_DRAW);
	sky_use_vao = use_vao;
	if (use_vao)
	{
		glGenVertexArrays(1, &sky_vao);
		glBindVertexArray(sky_vao);
		glEnableVertexAttribArray((GLuint) sky_position_location);
		glVertexAttribPointer((GLuint) sky_position_location, 2,
				      GL_FLOAT, GL_FALSE, 2 * sizeof (gfloat),
				      (const void *) (uintptr_t) 0);
		glBindVertexArray(0);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	return TRUE;
}

void christmas_direct_gl_sky_draw(gfloat aspect, gfloat time)
{
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glUseProgram(sky_program);
	glUniform1f(sky_clock_location, time * 0.16f);
	glUniform1f(sky_aspect_location, aspect);
	if (sky_use_vao)
		glBindVertexArray(sky_vao);
	else
	{
		glBindBuffer(GL_ARRAY_BUFFER, sky_vbo);
		glEnableVertexAttribArray((GLuint) sky_position_location);
		glVertexAttribPointer((GLuint) sky_position_location, 2,
				      GL_FLOAT, GL_FALSE, 2 * sizeof (gfloat),
				      (const void *) (uintptr_t) 0);
	}
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	if (sky_use_vao)
		glBindVertexArray(0);
	else
	{
		glDisableVertexAttribArray((GLuint) sky_position_location);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}
	glUseProgram(0);
	glDepthMask(GL_TRUE);
	glEnable(GL_DEPTH_TEST);
}

void christmas_direct_gl_sky_cleanup(void)
{
	if (sky_vao)
		glDeleteVertexArrays(1, &sky_vao);
	sky_vao = 0;
	if (sky_vbo)
		glDeleteBuffers(1, &sky_vbo);
	sky_vbo = 0;
	sky_use_vao = FALSE;
	if (sky_program)
		glDeleteProgram(sky_program);
	sky_program = 0;
}
