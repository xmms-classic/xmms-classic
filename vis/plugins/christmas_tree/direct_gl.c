/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "direct_gl.h"

#include <epoxy/gl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <cglm/cglm.h>

#include "shaders.h"

#define REFERENCE_ASPECT (4.0f / 3.0f)

typedef struct
{
	GLuint vao;
	GLuint vbo;
	GLuint ebo;
	GLsizei count;
	guint material_index;
	gboolean has_vao;
} GpuPrimitive;

static GLuint scene_program;
static GLint mvp_location;
static GLint base_color_location;
static GLint emissive_location;
static GLint position_location;
static GLint normal_location;
static GLuint sky_program;
static GLint sky_aspect_location;
static GLint sky_position_location;
static GLuint sky_vbo;
static GLuint sky_vao;
static gboolean sky_use_vao;
static GpuPrimitive *gpu_primitives;
static guint gpu_primitive_count;
static gboolean initialized;
static gboolean failed;

static GLuint compile_shader(GLenum type, const gchar *source)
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
		g_warning("christmas tree shader failed: %s", log);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

static GLuint link_program(const ShaderPair *sources)
{
	GLuint vertex_shader = compile_shader(GL_VERTEX_SHADER,
					      sources->vertex);
	GLuint fragment_shader = compile_shader(GL_FRAGMENT_SHADER,
						sources->fragment);
	GLuint program;
	GLint ok = 0;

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
		g_warning("christmas tree link failed: %s", log);
		glDeleteProgram(program);
		return 0;
	}
	return program;
}

static gboolean create_scene_program(void)
{
	ShaderPair sources =
		christmas_scene_shader_sources();

	scene_program = link_program(&sources);
	if (!scene_program)
		return FALSE;
	mvp_location = glGetUniformLocation(scene_program, "mvp");
	base_color_location = glGetUniformLocation(scene_program, "base_color");
	emissive_location = glGetUniformLocation(scene_program, "emissive");
	position_location = glGetAttribLocation(scene_program, "position");
	normal_location = glGetAttribLocation(scene_program, "normal");
	return TRUE;
}

static gboolean create_sky_program(void)
{
	ShaderPair sources =
		christmas_sky_shader_sources();

	sky_program = link_program(&sources);
	if (!sky_program)
		return FALSE;
	sky_aspect_location = glGetUniformLocation(sky_program, "aspect");
	sky_position_location =
		glGetAttribLocation(sky_program, "position");
	return TRUE;
}

static gboolean upload_primitive(GpuPrimitive *gpu, const ChristmasPrimitive *prim,
				 gboolean use_vao)
{
	gfloat *vertices = g_new(gfloat, (gsize) prim->vertex_count * 6u);
	guint i;

	for (i = 0; i < prim->vertex_count; i++)
	{
		memcpy(&vertices[i * 6u], &prim->positions[i * 3u],
		       sizeof (gfloat) * 3u);
		memcpy(&vertices[i * 6u + 3u], &prim->normals[i * 3u],
		       sizeof (gfloat) * 3u);
	}
	glGenBuffers(1, &gpu->vbo);
	glBindBuffer(GL_ARRAY_BUFFER, gpu->vbo);
	glBufferData(GL_ARRAY_BUFFER,
		     (GLsizeiptr) ((gsize) prim->vertex_count * 6u *
				   sizeof (gfloat)),
		     vertices, GL_STATIC_DRAW);
	g_free(vertices);
	glGenBuffers(1, &gpu->ebo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->ebo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER,
		     (GLsizeiptr) ((gsize) prim->index_count * sizeof (guint32)),
		     prim->indices, GL_STATIC_DRAW);
	gpu->count = (GLsizei) prim->index_count;
	gpu->material_index = prim->material_index;
	gpu->has_vao = use_vao;
	if (use_vao)
	{
		glGenVertexArrays(1, &gpu->vao);
		glBindVertexArray(gpu->vao);
		glBindBuffer(GL_ARRAY_BUFFER, gpu->vbo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->ebo);
		glEnableVertexAttribArray((GLuint) position_location);
		glEnableVertexAttribArray((GLuint) normal_location);
		glVertexAttribPointer((GLuint) position_location, 3, GL_FLOAT,
				      GL_FALSE, 6 * sizeof (gfloat),
				      (const void *) (uintptr_t) 0);
		glVertexAttribPointer((GLuint) normal_location, 3, GL_FLOAT,
				      GL_FALSE, 6 * sizeof (gfloat),
				      (const void *) (uintptr_t)
					      (3 * sizeof (gfloat)));
		glBindVertexArray(0);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
	return TRUE;
}

static gboolean initialize_sky(gboolean use_vao)
{
	static const gfloat vertices[] = {
		-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f
	};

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

static gboolean initialize(const ChristmasModel *model)
{
	gboolean use_vao;
	guint i;

	if (initialized)
		return !failed;
	initialized = TRUE;
	use_vao = !christmas_shader_context_is_gles();
	if (!create_scene_program() || !create_sky_program() ||
	    !initialize_sky(use_vao))
	{
		failed = TRUE;
		return FALSE;
	}
	gpu_primitive_count = model->primitive_count;
	gpu_primitives = g_new0(GpuPrimitive, gpu_primitive_count);
	for (i = 0; i < gpu_primitive_count; i++)
	{
		if (!upload_primitive(&gpu_primitives[i],
				      &model->primitives[i], use_vao))
		{
			failed = TRUE;
			return FALSE;
		}
	}
	return TRUE;
}

static void draw_sky(gfloat aspect)
{
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glUseProgram(sky_program);
	glUniform1f(sky_aspect_location, aspect);
	if (sky_use_vao)
	{
		glBindVertexArray(sky_vao);
	}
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
	{
		glBindVertexArray(0);
	}
	else
	{
		glDisableVertexAttribArray((GLuint) sky_position_location);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}
	glUseProgram(0);
	glDepthMask(GL_TRUE);
	glEnable(GL_DEPTH_TEST);
}

static void draw_primitive(const GpuPrimitive *gpu)
{
	if (gpu->has_vao)
	{
		glBindVertexArray(gpu->vao);
	}
	else
	{
		glBindBuffer(GL_ARRAY_BUFFER, gpu->vbo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->ebo);
		glEnableVertexAttribArray((GLuint) position_location);
		glEnableVertexAttribArray((GLuint) normal_location);
		glVertexAttribPointer((GLuint) position_location, 3, GL_FLOAT,
				      GL_FALSE, 6 * sizeof (gfloat),
				      (const void *) (uintptr_t) 0);
		glVertexAttribPointer((GLuint) normal_location, 3, GL_FLOAT,
				      GL_FALSE, 6 * sizeof (gfloat),
				      (const void *) (uintptr_t)
					      (3 * sizeof (gfloat)));
	}
	glDrawElements(GL_TRIANGLES, gpu->count, GL_UNSIGNED_INT,
		       (const void *) (uintptr_t) 0);
	if (gpu->has_vao)
	{
		glBindVertexArray(0);
	}
	else
	{
		glDisableVertexAttribArray((GLuint) position_location);
		glDisableVertexAttribArray((GLuint) normal_location);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
	}
}

static void scene_matrix(gfloat aspect, mat4 mvp)
{
	vec3 eye = { 0.0f, 2.0f, 6.2f };
	vec3 center = { 0.0f, 1.25f, 0.0f };
	vec3 up = { 0.0f, 1.0f, 0.0f };
	gfloat vfov = glm_rad(45.0f);
	mat4 projection;
	mat4 view;

	if (aspect < REFERENCE_ASPECT)
		vfov = 2.0f * atanf(tanf(vfov * 0.5f) *
				    (REFERENCE_ASPECT / aspect));
	glm_perspective(vfov, aspect, 0.1f, 100.0f, projection);
	glm_lookat(eye, center, up, view);
	glm_mat4_mul(projection, view, mvp);
}

void christmas_direct_gl_render(const ChristmasModel *model)
{
	GLint viewport[4];
	gfloat aspect;
	mat4 mvp = GLM_MAT4_IDENTITY_INIT;
	guint i;

	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	glDepthMask(GL_TRUE);
	glClearColor(0.01f, 0.02f, 0.06f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glGetIntegerv(GL_VIEWPORT, viewport);
	if (viewport[2] <= 0 || viewport[3] <= 0)
		return;
	aspect = (gfloat) viewport[2] / (gfloat) viewport[3];
	if (!model || !initialize(model))
		return;
	draw_sky(aspect);
	scene_matrix(aspect, mvp);
	glEnable(GL_DEPTH_TEST);
	glUseProgram(scene_program);
	glUniformMatrix4fv(mvp_location, 1, GL_FALSE, &mvp[0][0]);
	for (i = 0; i < gpu_primitive_count; i++)
	{
		const GpuPrimitive *gpu = &gpu_primitives[i];
		const ChristmasMaterial *material = &model->materials[0];

		if (gpu->material_index < model->material_count)
			material = &model->materials[gpu->material_index];
		glUniform4fv(base_color_location, 1, material->base_color);
		glUniform3fv(emissive_location, 1, material->emissive);
		draw_primitive(gpu);
	}
	glBindVertexArray(0);
	glUseProgram(0);
}

void christmas_direct_gl_cleanup(void)
{
	guint i;

	if (gpu_primitives)
	{
		for (i = 0; i < gpu_primitive_count; i++)
		{
			if (gpu_primitives[i].vao)
				glDeleteVertexArrays(1, &gpu_primitives[i].vao);
			if (gpu_primitives[i].vbo)
				glDeleteBuffers(1, &gpu_primitives[i].vbo);
			if (gpu_primitives[i].ebo)
				glDeleteBuffers(1, &gpu_primitives[i].ebo);
		}
		g_free(gpu_primitives);
	}
	gpu_primitives = NULL;
	gpu_primitive_count = 0;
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
	if (scene_program)
		glDeleteProgram(scene_program);
	scene_program = 0;
	initialized = FALSE;
	failed = FALSE;
}
