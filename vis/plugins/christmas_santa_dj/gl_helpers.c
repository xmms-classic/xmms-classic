/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "gl_helpers.h"
#include "libxmms/trace.h"

#include <math.h>
#include <pango/pangocairo.h>
#include <stdint.h>
#include <string.h>

/* Four strips keep long UTF-8 titles within the GLES texture size limit. */
static void upload_ticker(ChristmasTicker *ticker)
{
	const gchar *text = ticker->title && *ticker->title ?
		ticker->title : "XMMS CLASSIC   •   SANTA DJ";
	g_autofree gchar *upper = g_utf8_strup(text, -1);
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 2048, 128);
	cairo_t *cr = cairo_create(surface);
	PangoFontDescription *font = pango_font_description_from_string("DejaVu Sans Mono Bold 16px");
	PangoLayout *layout = pango_cairo_create_layout(cr);
	gint height;

	pango_layout_set_font_description(layout, font);
	pango_layout_set_single_paragraph_mode(layout, TRUE);
	pango_layout_set_text(layout, upper, -1);
	pango_layout_get_pixel_size(layout, &ticker->width, &height);
	ticker->width = MIN(ticker->width + 52, 8192);
	cairo_set_source_rgb(cr, 1, 1, 1);
	for (gint i = 0; i * 2048 < ticker->width; i++)
	{
		cairo_move_to(cr, -2048 * i, i * 32 + (32 - height) / 2);
		pango_cairo_show_layout(cr, layout);
	}
	cairo_surface_flush(surface);
	gint64 started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2048, 128, 0, GL_RGBA,
		     GL_UNSIGNED_BYTE, cairo_image_surface_get_data(surface));
	xmms_trace_stage_waited("vis.gl.ticker-upload", started);
	g_object_unref(layout);
	pango_font_description_free(font);
	cairo_destroy(cr);
	cairo_surface_destroy(surface);
}

void christmas_gl_ticker_bind(ChristmasTicker *ticker, gdouble time,
			      GLint location,
			      ChristmasRenderQuality quality)
{
	glActiveTexture(GL_TEXTURE0);
	if (!ticker->texture)
	{
		glGenTextures(1, &ticker->texture);
		glBindTexture(GL_TEXTURE_2D, ticker->texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		ticker->dirty = TRUE;
	}
	else
		glBindTexture(GL_TEXTURE_2D, ticker->texture);
	if (ticker->dirty &&
	    christmas_render_quality_allow_title_upload(quality,
							ticker->has_content))
	{
		upload_ticker(ticker);
		ticker->start = time;
		ticker->dirty = FALSE;
		ticker->has_content = TRUE;
		ticker->deferred = FALSE;
	}
	else if (ticker->dirty && !ticker->deferred)
	{
		ticker->deferred = TRUE;
		xmms_trace_stage("vis.santa.title-deferred", NULL);
	}
	glUniform2f(location, ticker->width,
		    ticker->width > 0 ?
			    fmod((time - ticker->start) * 32, ticker->width) : 0);
}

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

static ChristmasPart classify(const gchar *name)
{
	static const struct { const gchar *prefix; ChristmasPart part; } parts[] = {
		{ "Fir", FIR }, { "Chain", FIR }, { "Cap", FIR },
		{ "Bauble_", FIR }, { "StarTopper", FIR },
		{ "Santa", SANTA }, { "Coat", COAT }, { "Sleeve", SLEEVE },
		{ "HeadphoneArm", HEADPHONE_ARM },
		{ "Pipe", PIPE_BOWL }, { "Ember", EMBER }, { "Scratch", SCRATCH },
		{ "ElfA", ELF_A }, { "ElfB", ELF_B }, { "BootA", BOOT_A },
		{ "StepLeft", STEP_LEFT }, { "StepRight", STEP_RIGHT },
		{ "SockLeft", SOCK_LEFT }, { "SockRight", SOCK_RIGHT },
		{ "Meter_", METER }, { "Mirror", MIRROR },
		{ "Timber", TIMBER }, { "Boards", FLOOR_BOARDS }, { "Drape", TIMBER },
		{ "Fairy", FAIRY }, { "Lantern", LANTERN },
		{ "Yoke", YOKE }, { "Head", HEAD }, { "Lens", LENS }, { "Ticker", TICKER }
	};

	for (guint i = 0; name && i < G_N_ELEMENTS(parts); i++)
		if (g_str_has_prefix(name, parts[i].prefix))
			return parts[i].part;
	return CABIN;
}

/* Merge rigid parts by material once. Keep individual light pivots and meters. */
ChristmasGpuMesh *christmas_gl_upload_scene(const ChristmasModel *model, guint *count,
					    gboolean vao, GLint position, GLint normal)
{
	ChristmasGpuMesh *meshes = g_new0(ChristmasGpuMesh, model->primitive_count);
	g_autofree ChristmasPart *parts = g_new(ChristmasPart, model->primitive_count);
	g_autofree gboolean *used = g_new0(gboolean, model->primitive_count);

	*count = 0;
	for (guint i = 0; i < model->primitive_count; i++)
		parts[i] = classify(model->primitives[i].name);
	for (guint i = 0; i < model->primitive_count; i++)
	{
		const ChristmasPrimitive *first = &model->primitives[i];
		ChristmasPart part = parts[i];
		ChristmasPrimitive batch = { .name = first->name,
					     .material_index = first->material_index };

		if (used[i])
			continue;
		if (part == METER || part == MIRROR || part == LANTERN || part == FAIRY ||
		    part == YOKE || part == HEAD || part == LENS ||
		    g_str_has_prefix(first->name, "Bauble_") ||
		    g_str_equal(first->name, "StarTopper"))
		{
			christmas_gl_upload_primitive(&meshes[(*count)++], first,
						      vao, position, normal);
			continue;
		}
		g_autoptr(GArray) positions = g_array_new(FALSE, FALSE, sizeof (vec3));
		g_autoptr(GArray) normals = g_array_new(FALSE, FALSE, sizeof (vec3));
		g_autoptr(GArray) indices = g_array_new(FALSE, FALSE, sizeof (guint32));
		for (guint j = i; j < model->primitive_count; j++)
		{
			const ChristmasPrimitive *p = &model->primitives[j];

			if (parts[j] != part || p->material_index != batch.material_index ||
			    (part == FIR && (g_str_has_prefix(p->name, "Bauble_") ||
					     g_str_equal(p->name, "StarTopper"))))
				continue;
			used[j] = TRUE;
			for (guint k = 0; k < p->index_count; k++)
			{
				guint32 index = p->indices[k] + positions->len;
				g_array_append_val(indices, index);
			}
			g_array_append_vals(positions, p->positions, p->vertex_count);
			g_array_append_vals(normals, p->normals, p->vertex_count);
		}
		batch.vertex_count = positions->len;
		batch.index_count = indices->len;
		batch.positions = (gfloat *) positions->data;
		batch.normals = (gfloat *) normals->data;
		batch.indices = (guint32 *) indices->data;
		christmas_gl_upload_primitive(&meshes[(*count)++], &batch, vao, position, normal);
	}
	return meshes;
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
	gpu->part = classify(prim->name);
	if (gpu->part == YOKE || gpu->part == HEAD || gpu->part == LENS)
		gpu->channel = g_ascii_strtoull(prim->name + 4, NULL, 10);
	gpu->phase = 0.0f;
	if (gpu->part == METER)
		gpu->channel = g_ascii_strtoull(prim->name + strlen("Meter_"), NULL, 10);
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
