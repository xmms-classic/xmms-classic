/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <math.h>
#include <string.h>
#include <unistd.h>

#include "gltf_loader.h"

#ifndef MODEL_PATH
#define MODEL_PATH \
	"../vis/plugins/christmas_tree/assets/christmas_tree.glb"
#endif

static void test_loads_committed_model(void)
{
	GError *error = NULL;
	ChristmasModel *model = christmas_model_load(MODEL_PATH, &error);
	const ChristmasAnchor *top;
	const ChristmasAnchor *root;
	guint i;
	gboolean green = FALSE;
	gboolean brown = FALSE;

	g_assert_no_error(error);
	g_assert_nonnull(model);
	g_assert_cmpuint(model->primitive_count, >=, 2);
	g_assert_cmpuint(model->material_count, >=, 2);
	for (i = 0; i < model->primitive_count; i++)
	{
		const ChristmasPrimitive *primitive = &model->primitives[i];
		guint j;

		g_assert_cmpuint(primitive->vertex_count, >, 0);
		g_assert_cmpuint(primitive->index_count, >, 0);
		g_assert_cmpuint(primitive->index_count % 3, ==, 0);
		g_assert_cmpuint(primitive->material_index, <,
				 model->material_count);
		for (j = 0; j < primitive->vertex_count; j++)
		{
			guint axis;

			for (axis = 0; axis < 3; axis++)
			{
				gfloat value =
					primitive->positions[j * 3 + axis];

				g_assert_true(isfinite(value));
			}
			g_assert_true(isfinite(
				primitive->normals[j * 3]));
		}
		for (j = 0; j < primitive->index_count; j++)
			g_assert_cmpuint(primitive->indices[j], <,
					 primitive->vertex_count);
	}
	for (i = 0; i < model->material_count; i++)
	{
		const ChristmasMaterial *material = &model->materials[i];

		if (material->base_color[1] > material->base_color[0] &&
		    material->base_color[1] > material->base_color[2])
			green = TRUE;
		if (material->base_color[0] > material->base_color[1] &&
		    material->base_color[0] > material->base_color[2])
			brown = TRUE;
	}
	g_assert_true(green);
	g_assert_true(brown);
	g_assert_cmpfloat(model->min[1], <=, 0.05);
	g_assert_cmpfloat(model->max[1], >=, 2.8);
	g_assert_cmpfloat(model->max[0] - model->min[0], <=, 4.0);
	top = christmas_model_find_anchor(model, "TreeTop");
	g_assert_nonnull(top);
	g_assert_cmpfloat(top->translation[1], >, 2.5);
	root = christmas_model_find_anchor(model, "TreeRoot");
	g_assert_nonnull(root);
	g_assert_cmpfloat(fabsf(root->translation[1]), <, 0.01);
	christmas_model_free(model);
}

static void test_rejects_missing_file(void)
{
	GError *error = NULL;
	ChristmasModel *model = christmas_model_load(
		"/nonexistent/christmas_tree/missing.glb", &error);

	g_assert_null(model);
	g_assert_nonnull(error);
	g_assert_true(strstr(error->message, "Could not read") != NULL);
	g_error_free(error);
}

static void test_rejects_corrupt_file(void)
{
	GError *error = NULL;
	gchar *path = NULL;
	gint fd = g_file_open_tmp("xmms-christmas-tree-XXXXXX", &path, NULL);
	ChristmasModel *model;

	g_assert_cmpint(fd, >=, 0);
	{
		gboolean written = g_file_set_contents(path, "not a glTF file",
						       -1, NULL);

		g_assert_true(written);
	}
	close(fd);
	model = christmas_model_load(path, &error);
	g_assert_null(model);
	g_assert_nonnull(error);
	g_assert_true(strstr(error->message, "Invalid glTF") != NULL);
	g_error_free(error);
	g_unlink(path);
	g_free(path);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/christmas-tree/gltf/loads-committed-model",
			test_loads_committed_model);
	g_test_add_func("/christmas-tree/gltf/rejects-missing-file",
			test_rejects_missing_file);
	g_test_add_func("/christmas-tree/gltf/rejects-corrupt-file",
			test_rejects_corrupt_file);
	return g_test_run();
}
