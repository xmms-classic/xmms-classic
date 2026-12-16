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

typedef struct
{
	GLuint vao;
	GLuint vbo;
	GLuint ebo;
	GLsizei count;
	guint material_index;
	gboolean has_vao;
} GpuPrimitive;

static GLuint program;
static GLint mvp_location;
static GLint base_color_location;
static GLint emissive_location;
static GLint position_location;
static GLint normal_location;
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

static gboolean context_is_gles(void)
{
	const gchar *version = (const gchar *) glGetString(GL_VERSION);

	return version && g_str_has_prefix(version, "OpenGL ES");
}

static gboolean context_needs_core_glsl(void)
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

static gboolean create_program(void)
{
	static const gchar *gles_vertex =
		"#version 100\n"
		"precision mediump float;\n"
		"uniform mat4 mvp;\n"
		"attribute vec3 position;\n"
		"attribute vec3 normal;\n"
		"varying vec3 vertex_normal;\n"
		"void main() {\n"
		"  gl_Position = mvp * vec4(position, 1.0);\n"
		"  vertex_normal = normal;\n"
		"}\n";
	static const gchar *gles_fragment =
		"#version 100\n"
		"precision mediump float;\n"
		"uniform vec4 base_color;\n"
		"uniform vec3 emissive;\n"
		"varying vec3 vertex_normal;\n"
		"void main() {\n"
		"  vec3 light = normalize(vec3(0.4, 0.8, 0.6));\n"
		"  float shade = 0.35 + 0.75 * max(dot(normalize(vertex_normal), light), 0.0);\n"
		"  gl_FragColor = vec4(base_color.rgb * shade + emissive, 1.0);\n"
		"}\n";
	static const gchar *legacy_vertex =
		"#version 120\n"
		"uniform mat4 mvp;\n"
		"attribute vec3 position;\n"
		"attribute vec3 normal;\n"
		"varying vec3 vertex_normal;\n"
		"void main() {\n"
		"  gl_Position = mvp * vec4(position, 1.0);\n"
		"  vertex_normal = normal;\n"
		"}\n";
	static const gchar *legacy_fragment =
		"#version 120\n"
		"uniform vec4 base_color;\n"
		"uniform vec3 emissive;\n"
		"varying vec3 vertex_normal;\n"
		"void main() {\n"
		"  vec3 light = normalize(vec3(0.4, 0.8, 0.6));\n"
		"  float shade = 0.35 + 0.75 * max(dot(normalize(vertex_normal), light), 0.0);\n"
		"  gl_FragColor = vec4(base_color.rgb * shade + emissive, 1.0);\n"
		"}\n";
	static const gchar *core_vertex =
		"#version 150\n"
		"uniform mat4 mvp;\n"
		"in vec3 position;\n"
		"in vec3 normal;\n"
		"out vec3 vertex_normal;\n"
		"void main() {\n"
		"  gl_Position = mvp * vec4(position, 1.0);\n"
		"  vertex_normal = normal;\n"
		"}\n";
	static const gchar *core_fragment =
		"#version 150\n"
		"uniform vec4 base_color;\n"
		"uniform vec3 emissive;\n"
		"in vec3 vertex_normal;\n"
		"out vec4 fragment_colour;\n"
		"void main() {\n"
		"  vec3 light = normalize(vec3(0.4, 0.8, 0.6));\n"
		"  float shade = 0.35 + 0.75 * max(dot(normalize(vertex_normal), light), 0.0);\n"
		"  fragment_colour = vec4(base_color.rgb * shade + emissive, 1.0);\n"
		"}\n";
	const gchar *vertex_source = gles_vertex;
	const gchar *fragment_source = gles_fragment;
	GLuint vertex_shader;
	GLuint fragment_shader;
	GLint ok = 0;

	if (!context_is_gles())
	{
		if (context_needs_core_glsl())
		{
			vertex_source = core_vertex;
			fragment_source = core_fragment;
		}
		else
		{
			vertex_source = legacy_vertex;
			fragment_source = legacy_fragment;
		}
	}
	vertex_shader = compile_shader(GL_VERTEX_SHADER, vertex_source);
	fragment_shader = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
	if (!vertex_shader || !fragment_shader)
	{
		if (vertex_shader)
			glDeleteShader(vertex_shader);
		if (fragment_shader)
			glDeleteShader(fragment_shader);
		return FALSE;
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
		program = 0;
		return FALSE;
	}
	mvp_location = glGetUniformLocation(program, "mvp");
	base_color_location = glGetUniformLocation(program, "base_color");
	emissive_location = glGetUniformLocation(program, "emissive");
	position_location = glGetAttribLocation(program, "position");
	normal_location = glGetAttribLocation(program, "normal");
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

static gboolean initialize(const ChristmasModel *model)
{
	gboolean use_vao;
	guint i;

	if (initialized)
		return !failed;
	initialized = TRUE;
	if (!create_program())
	{
		failed = TRUE;
		return FALSE;
	}
	use_vao = !context_is_gles();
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

void christmas_direct_gl_render(const ChristmasModel *model)
{
	GLint viewport[4];
	mat4 projection;
	mat4 view;
	mat4 mvp;
	vec3 eye = { 0.0f, 1.85f, 5.4f };
	vec3 center = { 0.0f, 1.45f, 0.0f };
	vec3 up = { 0.0f, 1.0f, 0.0f };
	gfloat aspect;
	guint i;

	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	glDepthMask(GL_TRUE);
	glClearColor(0.015f, 0.025f, 0.08f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (!model || !initialize(model))
		return;
	glGetIntegerv(GL_VIEWPORT, viewport);
	if (viewport[2] <= 0 || viewport[3] <= 0)
		return;
	aspect = (gfloat) viewport[2] / (gfloat) viewport[3];
	glm_perspective(glm_rad(45.0f), aspect, 0.1f, 100.0f, projection);
	glm_lookat(eye, center, up, view);
	glm_mat4_mul(projection, view, mvp);
	glUseProgram(program);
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
	if (program)
		glDeleteProgram(program);
	program = 0;
	initialized = FALSE;
	failed = FALSE;
}
