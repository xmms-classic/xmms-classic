/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "placeholder_gl.h"

#include <epoxy/gl.h>
#include <stdint.h>

#include "gl_helpers.h"
#include "placeholder.h"
#include "shaders.h"

static GLuint placeholder_program;
static GLint placeholder_position_location;
static GLint placeholder_texcoord_location;
static GLint placeholder_image_location;
static GLuint placeholder_texture;
static GLuint placeholder_vbo;
static GLuint placeholder_vao;
static gboolean placeholder_use_vao;
static gboolean placeholder_initialized;
static gboolean placeholder_failed;
static guint8 *placeholder_pixels;

static gboolean initialize_placeholder(void)
{
	static const GLfloat vertices[] = {
		-1.0f, -1.0f, 0.0f, 1.0f,
		 1.0f, -1.0f, 1.0f, 1.0f,
		-1.0f,  1.0f, 0.0f, 0.0f,
		 1.0f,  1.0f, 1.0f, 0.0f
	};
	ShaderPair sources;

	if (placeholder_initialized)
		return !placeholder_failed;
	placeholder_initialized = TRUE;
	sources = christmas_placeholder_shader_sources();
	placeholder_program = vis_plugin_gl_link_program(&sources,
							 "Santa DJ");
	if (!placeholder_program)
	{
		placeholder_failed = TRUE;
		return FALSE;
	}
	placeholder_position_location =
		glGetAttribLocation(placeholder_program, "position");
	placeholder_texcoord_location =
		glGetAttribLocation(placeholder_program, "texcoord");
	placeholder_image_location =
		glGetUniformLocation(placeholder_program, "image");
	glGenTextures(1, &placeholder_texture);
	glBindTexture(GL_TEXTURE_2D, placeholder_texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);
	glGenBuffers(1, &placeholder_vbo);
	glBindBuffer(GL_ARRAY_BUFFER, placeholder_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof (vertices), vertices,
		     GL_STATIC_DRAW);
	placeholder_use_vao = !vis_plugin_gl_context_is_gles();
	if (placeholder_use_vao)
	{
		glGenVertexArrays(1, &placeholder_vao);
		glBindVertexArray(placeholder_vao);
		glBindBuffer(GL_ARRAY_BUFFER, placeholder_vbo);
		glEnableVertexAttribArray(
			(GLuint) placeholder_position_location);
		glEnableVertexAttribArray(
			(GLuint) placeholder_texcoord_location);
		glVertexAttribPointer(
			(GLuint) placeholder_position_location, 2, GL_FLOAT,
			GL_FALSE, 4 * sizeof (GLfloat),
			(const void *) (uintptr_t) 0);
		glVertexAttribPointer(
			(GLuint) placeholder_texcoord_location, 2, GL_FLOAT,
			GL_FALSE, 4 * sizeof (GLfloat),
			(const void *) (uintptr_t) (2 * sizeof (GLfloat)));
		glBindVertexArray(0);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	return TRUE;
}

void christmas_placeholder_gl_render(const ChristmasAudioAnalysis *animation,
				     ChristmasRenderQuality quality)
{
	GLint viewport[4];
	guint width;
	guint height;
	guint8 *pixels;

	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glClearColor(0.01f, 0.02f, 0.06f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
	glGetIntegerv(GL_VIEWPORT, viewport);
	if (viewport[2] <= 0 || viewport[3] <= 0)
		return;
	if (!animation || !initialize_placeholder())
		return;
	width = (guint) viewport[2];
	height = (guint) viewport[3];
	pixels = g_try_realloc(placeholder_pixels,
			       (gsize) width * height * 4);
	if (!pixels)
		return;
	placeholder_pixels = pixels;
	christmas_placeholder_fill_quality(placeholder_pixels, width, height,
					   width * 4, animation, quality);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, placeholder_texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei) width,
		     (GLsizei) height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
		     placeholder_pixels);
	glUseProgram(placeholder_program);
	glUniform1i(placeholder_image_location, 0);
	if (placeholder_use_vao)
	{
		glBindVertexArray(placeholder_vao);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glBindVertexArray(0);
	}
	else
	{
		glBindBuffer(GL_ARRAY_BUFFER, placeholder_vbo);
		glEnableVertexAttribArray(
			(GLuint) placeholder_position_location);
		glEnableVertexAttribArray(
			(GLuint) placeholder_texcoord_location);
		glVertexAttribPointer(
			(GLuint) placeholder_position_location, 2, GL_FLOAT,
			GL_FALSE, 4 * sizeof (GLfloat),
			(const void *) (uintptr_t) 0);
		glVertexAttribPointer(
			(GLuint) placeholder_texcoord_location, 2, GL_FLOAT,
			GL_FALSE, 4 * sizeof (GLfloat),
			(const void *) (uintptr_t) (2 * sizeof (GLfloat)));
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glDisableVertexAttribArray(
			(GLuint) placeholder_position_location);
		glDisableVertexAttribArray(
			(GLuint) placeholder_texcoord_location);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}
	glUseProgram(0);
	glBindTexture(GL_TEXTURE_2D, 0);
}

void christmas_placeholder_gl_cleanup(void)
{
	g_free(placeholder_pixels);
	placeholder_pixels = NULL;
	if (placeholder_texture)
		glDeleteTextures(1, &placeholder_texture);
	placeholder_texture = 0;
	if (placeholder_vbo)
		glDeleteBuffers(1, &placeholder_vbo);
	placeholder_vbo = 0;
	if (placeholder_vao)
		glDeleteVertexArrays(1, &placeholder_vao);
	placeholder_vao = 0;
	if (placeholder_program)
		glDeleteProgram(placeholder_program);
	placeholder_program = 0;
	placeholder_initialized = FALSE;
	placeholder_failed = FALSE;
}
