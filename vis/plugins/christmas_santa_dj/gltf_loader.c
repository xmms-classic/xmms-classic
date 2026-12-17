/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "gltf_loader.h"

#include <math.h>
#include <stdarg.h>
#include <string.h>

/* glTF JSON always uses a decimal point, regardless of LC_NUMERIC. */
#define CGLTF_ATOF(str) g_ascii_strtod((str), NULL)
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <cglm/cglm.h>

#define MODEL_ERROR (g_quark_from_static_string("christmas-tree-model"))

typedef struct
{
	const cgltf_data *data;
	ChristmasModel *model;
	GError **error;
} VisitContext;

static gboolean fail(VisitContext *ctx, const gchar *format, ...)
{
	va_list args;
	gchar *message;

	va_start(args, format);
	message = g_strdup_vprintf(format, args);
	va_end(args);
	g_set_error(ctx->error, MODEL_ERROR, 1, "%s", message);
	g_free(message);
	return FALSE;
}

static void extend_bounds(ChristmasModel *model, const gfloat p[3])
{
	guint axis;

	for (axis = 0; axis < 3; axis++)
	{
		if (p[axis] < model->min[axis])
			model->min[axis] = p[axis];
		if (p[axis] > model->max[axis])
			model->max[axis] = p[axis];
	}
}

static guint component_count(const cgltf_type type)
{
	return (guint) cgltf_num_components(type);
}

static gboolean load_primitive(VisitContext *ctx, const cgltf_node *node,
			       const cgltf_primitive *primitive,
			       mat4 world)
{
	const cgltf_accessor *position;
	const cgltf_accessor *normal;
	ChristmasPrimitive *out;
	guint i;
	mat3 normal_matrix;

	if (primitive->type != cgltf_primitive_type_triangles)
		return fail(ctx, "glTF model uses a non-triangle primitive");
	position = cgltf_find_accessor(primitive, cgltf_attribute_type_position,
				       0);
	if (!position || component_count(position->type) != 3)
		return fail(ctx, "glTF mesh %s has no vec3 positions",
			    node->mesh && node->mesh->name ?
				    node->mesh->name : "(unnamed)");
	normal = cgltf_find_accessor(primitive, cgltf_attribute_type_normal, 0);
	if (!normal || component_count(normal->type) != 3)
		return fail(ctx, "glTF mesh %s has no vec3 normals",
			    node->mesh && node->mesh->name ?
				    node->mesh->name : "(unnamed)");
	out = &ctx->model->primitives[ctx->model->primitive_count++];
	out->name = g_strdup(node->name ? node->name : "");
	out->vertex_count = (guint) position->count;
	out->positions = g_new(gfloat, out->vertex_count * 3u);
	out->normals = g_new(gfloat, out->vertex_count * 3u);
	out->material_index = primitive->material ?
		(guint) (primitive->material - ctx->data->materials) : 0;
	glm_mat4_pick3(world, normal_matrix);
	glm_mat3_inv(normal_matrix, normal_matrix);
	glm_mat3_transpose(normal_matrix);
	for (i = 0; i < out->vertex_count; i++)
	{
		gfloat raw_position[3];
		gfloat raw_normal[3];
		vec3 position_value;
		vec3 normal_value;

		if (!cgltf_accessor_read_float(position, i, raw_position, 3) ||
		    !cgltf_accessor_read_float(normal, i, raw_normal, 3))
			return fail(ctx, "glTF model has an unreadable vertex");
		glm_mat4_mulv3(world, raw_position, 1.0f, position_value);
		glm_mat3_mulv(normal_matrix, raw_normal, normal_value);
		glm_vec3_normalize(normal_value);
		memcpy(&out->positions[i * 3u], position_value,
		       sizeof (gfloat) * 3u);
		memcpy(&out->normals[i * 3u], normal_value,
		       sizeof (gfloat) * 3u);
		extend_bounds(ctx->model, position_value);
	}
	out->index_count = primitive->indices ?
		(guint) primitive->indices->count : out->vertex_count;
	out->indices = g_new(guint32, out->index_count);
	for (i = 0; i < out->index_count; i++)
	{
		out->indices[i] = primitive->indices ?
			(guint32) cgltf_accessor_read_index(primitive->indices, i) :
			i;
		if (out->indices[i] >= out->vertex_count)
			return fail(ctx, "glTF model has an out-of-range index");
	}
	return TRUE;
}

static gboolean visit_node(VisitContext *ctx, const cgltf_node *node)
{
	mat4 world;
	guint i;

	cgltf_node_transform_world(node, &world[0][0]);
	if (node->mesh)
	{
		for (i = 0; i < node->mesh->primitives_count; i++)
		{
			if (!load_primitive(ctx, node,
					    &node->mesh->primitives[i], world))
				return FALSE;
		}
	}
	else if (node->name && *node->name)
	{
		ChristmasAnchor *anchor;

		ctx->model->anchors = g_renew(ChristmasAnchor,
					      ctx->model->anchors,
					      ctx->model->anchor_count + 1u);
		anchor = &ctx->model->anchors[ctx->model->anchor_count++];
		anchor->name = g_strdup(node->name);
		anchor->translation[0] = world[3][0];
		anchor->translation[1] = world[3][1];
		anchor->translation[2] = world[3][2];
	}
	for (i = 0; i < node->children_count; i++)
	{
		if (!visit_node(ctx, node->children[i]))
			return FALSE;
	}
	return TRUE;
}

static gboolean load_materials(ChristmasModel *model,
			       const cgltf_data *data)
{
	guint i;

	model->material_count = data->materials_count ?
		(guint) data->materials_count : 1u;
	model->materials = g_new0(ChristmasMaterial, model->material_count);
	for (i = 0; i < model->material_count; i++)
	{
		ChristmasMaterial *material = &model->materials[i];

		material->base_color[0] = 1.0f;
		material->base_color[1] = 1.0f;
		material->base_color[2] = 1.0f;
		material->base_color[3] = 1.0f;
		material->metallic = 0.0f;
		material->roughness = 1.0f;
		if (i < data->materials_count)
		{
			const cgltf_material *source = &data->materials[i];

			if (source->has_pbr_metallic_roughness)
			{
				const cgltf_pbr_metallic_roughness *pbr =
					&source->pbr_metallic_roughness;

				memcpy(material->base_color,
				       pbr->base_color_factor,
				       sizeof (material->base_color));
				material->metallic = pbr->metallic_factor;
				material->roughness = pbr->roughness_factor;
			}
			memcpy(material->emissive, source->emissive_factor,
			       sizeof (material->emissive));
		}
	}
	return TRUE;
}

static guint count_primitives(const cgltf_node *node)
{
	guint count = node->mesh ?
		(guint) node->mesh->primitives_count : 0u;
	guint i;

	for (i = 0; i < node->children_count; i++)
		count += count_primitives(node->children[i]);
	return count;
}

ChristmasModel *christmas_model_load(const gchar *path, GError **error)
{
	cgltf_options options = { 0 };
	cgltf_data *data = NULL;
	cgltf_result result;
	gchar *contents = NULL;
	gsize length = 0;
	gchar *base_dir = NULL;
	ChristmasModel *model;
	VisitContext ctx;
	const cgltf_node *const *roots;
	guint root_count;
	guint primitive_count = 0;
	guint i;

	if (!path || !*path)
	{
		g_set_error(error, MODEL_ERROR, 1,
			    "Santa DJ model path is empty");
		return NULL;
	}
	if (!g_file_get_contents(path, &contents, &length, NULL))
	{
		g_set_error(error, MODEL_ERROR, 1,
			    "Could not read Santa DJ model %s", path);
		return NULL;
	}
	result = cgltf_parse(&options, contents, length, &data);
	if (result != cgltf_result_success)
	{
		g_set_error(error, MODEL_ERROR, 1,
			    "Invalid glTF model %s (parse result %d)",
			    path, (int) result);
		g_free(contents);
		return NULL;
	}
	base_dir = g_path_get_dirname(path);
	result = cgltf_load_buffers(&options, data, base_dir);
	if (result != cgltf_result_success)
	{
		g_set_error(error, MODEL_ERROR, 1,
			    "Could not load glTF buffers from %s (result %d)",
			    path, (int) result);
		cgltf_free(data);
		g_free(base_dir);
		g_free(contents);
		return NULL;
	}
	if (data->meshes_count == 0)
	{
		g_set_error(error, MODEL_ERROR, 1,
			    "glTF model %s contains no meshes", path);
		cgltf_free(data);
		g_free(base_dir);
		g_free(contents);
		return NULL;
	}
	if (data->scene)
	{
		roots = (const cgltf_node *const *) data->scene->nodes;
		root_count = (guint) data->scene->nodes_count;
	}
	else
	{
		roots = (const cgltf_node *const *) data->nodes;
		root_count = (guint) data->nodes_count;
	}
	for (i = 0; i < root_count; i++)
		primitive_count += count_primitives(roots[i]);
	model = g_new0(ChristmasModel, 1);
	model->min[0] = model->min[1] = model->min[2] = INFINITY;
	model->max[0] = model->max[1] = model->max[2] = -INFINITY;
	model->primitive_count = 0;
	model->primitives = g_new0(ChristmasPrimitive, primitive_count);
	if (!load_materials(model, data))
	{
		g_set_error(error, MODEL_ERROR, 1,
			    "Could not load glTF materials from %s", path);
		christmas_model_free(model);
		cgltf_free(data);
		g_free(base_dir);
		g_free(contents);
		return NULL;
	}
	ctx.data = data;
	ctx.model = model;
	ctx.error = error;
	for (i = 0; i < root_count; i++)
	{
		if (!visit_node(&ctx, roots[i]))
		{
			christmas_model_free(model);
			cgltf_free(data);
			g_free(base_dir);
			g_free(contents);
			return NULL;
		}
	}
	if (model->primitive_count == 0)
	{
		g_set_error(error, MODEL_ERROR, 1,
			    "glTF model %s contains no renderable primitives",
			    path);
		christmas_model_free(model);
		cgltf_free(data);
		g_free(base_dir);
		g_free(contents);
		return NULL;
	}
	cgltf_free(data);
	g_free(base_dir);
	g_free(contents);
	return model;
}

void christmas_model_free(ChristmasModel *model)
{
	guint i;

	if (!model)
		return;
	for (i = 0; i < model->primitive_count; i++)
	{
		g_free(model->primitives[i].name);
		g_free(model->primitives[i].positions);
		g_free(model->primitives[i].normals);
		g_free(model->primitives[i].indices);
	}
	g_free(model->primitives);
	g_free(model->materials);
	for (i = 0; i < model->anchor_count; i++)
		g_free(model->anchors[i].name);
	g_free(model->anchors);
	g_free(model);
}

const ChristmasAnchor *christmas_model_find_anchor(const ChristmasModel *model,
						   const gchar *name)
{
	guint i;

	if (!model || !name)
		return NULL;
	for (i = 0; i < model->anchor_count; i++)
	{
		if (g_strcmp0(model->anchors[i].name, name) == 0)
			return &model->anchors[i];
	}
	return NULL;
}
