/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_GLTF_LOADER_H
#define CHRISTMAS_TREE_GLTF_LOADER_H

#include <glib.h>

typedef struct
{
	gfloat base_color[4];
	gfloat emissive[3];
	gfloat metallic;
	gfloat roughness;
} ChristmasMaterial;

typedef struct
{
	gchar *name;
	gfloat *positions;
	gfloat *normals;
	guint vertex_count;
	guint32 *indices;
	guint index_count;
	guint material_index;
} ChristmasPrimitive;

typedef struct
{
	gchar *name;
	gfloat translation[3];
} ChristmasAnchor;

typedef struct
{
	ChristmasPrimitive *primitives;
	guint primitive_count;
	ChristmasMaterial *materials;
	guint material_count;
	ChristmasAnchor *anchors;
	guint anchor_count;
	gfloat min[3];
	gfloat max[3];
} ChristmasModel;

ChristmasModel *christmas_model_load(const gchar *path, GError **error);
void christmas_model_free(ChristmasModel *model);
const ChristmasAnchor *christmas_model_find_anchor(const ChristmasModel *model,
						   const gchar *name);

#endif
