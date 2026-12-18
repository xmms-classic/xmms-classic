/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "gl_helpers.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static void configure_vertex_layout(GLint position_location,
				    GLint normal_location)
{
	glEnableVertexAttribArray((GLuint) position_location);
	glEnableVertexAttribArray((GLuint) normal_location);
	glVertexAttribPointer((GLuint) position_location, 3, GL_FLOAT,
			      GL_FALSE, 6 * sizeof (gfloat),
			      (const void *) (uintptr_t) 0);
	glVertexAttribPointer((GLuint) normal_location, 3, GL_FLOAT,
			      GL_FALSE, 6 * sizeof (gfloat),
			      (const void *) (uintptr_t) (3 * sizeof (gfloat)));
}

void christmas_gl_upload_primitive(ChristmasGpuMesh *gpu,
				   const ChristmasPrimitive *prim,
				   gboolean use_vao, GLint position_location,
				   GLint normal_location)
{
	gfloat *vertices = g_new(gfloat, (gsize) prim->vertex_count * 6u);
	guint i;
	gfloat min[3] = { INFINITY, INFINITY, INFINITY };
	gfloat max[3] = { -INFINITY, -INFINITY, -INFINITY };

	for (i = 0; i < prim->vertex_count; i++)
	{
		guint axis;

		memcpy(&vertices[i * 6u], &prim->positions[i * 3u],
		       sizeof (gfloat) * 3u);
		memcpy(&vertices[i * 6u + 3u], &prim->normals[i * 3u],
		       sizeof (gfloat) * 3u);
		for (axis = 0; axis < 3; axis++)
		{
			gfloat value = prim->positions[i * 3u + axis];

			if (value < min[axis])
				min[axis] = value;
			if (value > max[axis])
				max[axis] = value;
		}
	}
	for (i = 0; i < 3; i++)
		gpu->pivot[i] = 0.5f * (min[i] + max[i]);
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
	gpu->ornament = prim->name &&
		g_str_has_prefix(prim->name, "Bauble_");
	gpu->star = prim->name &&
		g_strcmp0(prim->name, "StarTopper") == 0;
	if (prim->name)
	{
		static const struct { const gchar *prefix; ChristmasPart part; } parts[] = {
			{ "Fir", FIR }, { "Chain", FIR }, { "Cap", FIR },
			{ "Bauble_", FIR }, { "StarTopper", FIR },
			{ "Santa", SANTA },
			{ "HeadphoneArm", HEADPHONE_ARM },
			{ "Pipe", PIPE_BOWL }, { "Ember", EMBER },
			{ "Scratch", SCRATCH },
			{ "ElfA", ELF_A }, { "ElfB", ELF_B },
			{ "Meter_", METER }, { "Mirror", MIRROR },
			{ "Timber", TIMBER }, { "Boards", FLOOR_BOARDS },
			{ "Fairy", FAIRY }, { "Lantern", LANTERN }
		};

		for (i = 0; i < G_N_ELEMENTS(parts); i++)
			if (g_str_has_prefix(prim->name, parts[i].prefix))
			{
				gpu->part = parts[i].part;
				break;
			}
	}
	gpu->phase = 0.0f;
	if (gpu->part == METER)
		gpu->meter = g_ascii_strtoull(prim->name + strlen("Meter_"), NULL, 10);
	if (gpu->ornament)
		gpu->phase = (gfloat) g_ascii_strtoll(
			prim->name + strlen("Bauble_"), NULL, 10) * 0.73f;
	if (use_vao)
	{
		glGenVertexArrays(1, &gpu->vao);
		glBindVertexArray(gpu->vao);
		glBindBuffer(GL_ARRAY_BUFFER, gpu->vbo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->ebo);
		configure_vertex_layout(position_location, normal_location);
		glBindVertexArray(0);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void christmas_gl_init_bulb_mesh(ChristmasGpuMesh *gpu, gboolean use_vao,
				 GLint position_location,
				 GLint normal_location)
{
	gfloat positions[] = { -1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0 };
	guint32 indices[] = { 0, 1, 2, 0, 2, 3 };
	ChristmasPrimitive primitive = {
		.positions = positions,
		.normals = positions,
		.vertex_count = 4,
		.indices = indices,
		.index_count = 6
	};

	christmas_gl_upload_primitive(gpu, &primitive, use_vao,
				      position_location, normal_location);
}

void christmas_gl_init_snow_mesh(ChristmasGpuMesh *gpu, guint vertex_count,
				 const gfloat *vertices, gboolean use_vao,
				 GLint position_location,
				 GLint normal_location)
{
	guint32 *indices = g_new(guint32, vertex_count);
	guint i;

	for (i = 0; i < vertex_count; i++)
		indices[i] = i;
	glGenBuffers(1, &gpu->vbo);
	glBindBuffer(GL_ARRAY_BUFFER, gpu->vbo);
	glBufferData(GL_ARRAY_BUFFER,
		     (GLsizeiptr) ((gsize) vertex_count * 6u * sizeof (gfloat)),
		     vertices, GL_DYNAMIC_DRAW);
	glGenBuffers(1, &gpu->ebo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->ebo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER,
		     (GLsizeiptr) ((gsize) vertex_count * sizeof (guint32)),
		     indices, GL_STATIC_DRAW);
	g_free(indices);
	gpu->count = (GLsizei) vertex_count;
	gpu->material_index = 0;
	gpu->has_vao = use_vao;
	if (use_vao)
	{
		glGenVertexArrays(1, &gpu->vao);
		glBindVertexArray(gpu->vao);
		glBindBuffer(GL_ARRAY_BUFFER, gpu->vbo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->ebo);
		configure_vertex_layout(position_location, normal_location);
		glBindVertexArray(0);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void christmas_gl_update_snow_mesh(ChristmasGpuMesh *gpu,
				   const gfloat *vertices, guint float_count)
{
	glBindBuffer(GL_ARRAY_BUFFER, gpu->vbo);
	glBufferSubData(GL_ARRAY_BUFFER, 0,
			(GLsizeiptr) ((gsize) float_count * sizeof (gfloat)),
			vertices);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void christmas_gl_draw_primitive(const ChristmasGpuMesh *gpu,
				 GLint position_location,
				 GLint normal_location)
{
	if (gpu->has_vao)
	{
		glBindVertexArray(gpu->vao);
	}
	else
	{
		glBindBuffer(GL_ARRAY_BUFFER, gpu->vbo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->ebo);
		configure_vertex_layout(position_location, normal_location);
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

void christmas_gl_draw_transformed(const ChristmasGpuMesh *gpu,
				   mat4 base_mvp, mat4 model,
				   GLint mvp_location,
				   GLint position_location,
				   GLint normal_location)
{
	mat4 mvp;

	glm_mat4_mul(base_mvp, model, mvp);
	glUniformMatrix4fv(mvp_location, 1, GL_FALSE, &mvp[0][0]);
	christmas_gl_draw_primitive(gpu, position_location, normal_location);
}

void christmas_gl_delete_primitive(ChristmasGpuMesh *gpu)
{
	if (gpu->vao)
		glDeleteVertexArrays(1, &gpu->vao);
	if (gpu->vbo)
		glDeleteBuffers(1, &gpu->vbo);
	if (gpu->ebo)
		glDeleteBuffers(1, &gpu->ebo);
	memset(gpu, 0, sizeof (*gpu));
}
