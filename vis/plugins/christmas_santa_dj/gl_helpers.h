/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_GL_HELPERS_H
#define CHRISTMAS_TREE_GL_HELPERS_H

#include <epoxy/gl.h>

#include <cglm/cglm.h>

#include "gltf_loader.h"
#include "render_quality.h"
#include "vis_plugin_gl.h"

typedef enum
{
	CABIN,
	FIR,
	SANTA,
	COAT,
	SLEEVE,
	HEADPHONE_ARM,
	PIPE_BOWL,
	EMBER,
	SCRATCH,
	ELF_A,
	ELF_B,
	BOOT_A,
	STEP_LEFT,
	STEP_RIGHT,
	SOCK_LEFT,
	SOCK_RIGHT,
	YOKE,
	HEAD,
	LENS,
	TICKER,
	METER,
	MIRROR,
	TIMBER,
	FLOOR_BOARDS,
	FAIRY,
	LANTERN
} ChristmasPart;

typedef struct
{
	GLuint vao;
	GLuint vbo;
	GLuint ebo;
	GLsizei count;
	guint material_index;
	gboolean has_vao;
	gboolean ornament;
	gboolean star;
	guint channel;
	ChristmasPart part;
	gfloat phase;
	gfloat pivot[3];
} ChristmasGpuMesh;

ChristmasGpuMesh *christmas_gl_upload_scene(const ChristmasModel *model, guint *count,
					    gboolean vao, GLint position, GLint normal);

typedef struct
{
	GLuint texture;
	gchar *title;
	gboolean dirty;
	gboolean has_content;
	gboolean deferred;
	gint width;
	gdouble start;
} ChristmasTicker;

void christmas_gl_ticker_bind(ChristmasTicker *ticker, gdouble time,
			      GLint location,
			      ChristmasRenderQuality quality);

void christmas_gl_upload_primitive(ChristmasGpuMesh *gpu,
				   const ChristmasPrimitive *prim,
				   gboolean use_vao, GLint position_location,
				   GLint normal_location);
void christmas_gl_init_bulb_mesh(ChristmasGpuMesh *gpu, gboolean use_vao,
				 GLint position_location,
				 GLint normal_location);
void christmas_gl_init_snow_mesh(ChristmasGpuMesh *gpu, guint vertex_count,
				 const gfloat *vertices, gboolean use_vao,
				 GLint position_location,
				 GLint normal_location);
void christmas_gl_update_snow_mesh(ChristmasGpuMesh *gpu,
				   const gfloat *vertices, guint float_count);
void christmas_gl_draw_primitive(const ChristmasGpuMesh *gpu,
				 GLint position_location,
				 GLint normal_location);
void christmas_gl_draw_transformed(const ChristmasGpuMesh *gpu,
				   mat4 base_mvp, mat4 model,
				   GLint mvp_location,
				   GLint position_location,
				   GLint normal_location);
void christmas_gl_delete_primitive(ChristmasGpuMesh *gpu);

#endif
