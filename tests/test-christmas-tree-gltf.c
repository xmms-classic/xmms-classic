/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <locale.h>
#include <math.h>
#include <string.h>
#include <unistd.h>

#include "gltf_loader.h"

#ifndef MODEL_PATH
#define MODEL_PATH \
	"../vis/plugins/christmas_santa_dj/assets/christmas_santa_dj.glb"
#endif

static void test_loads_committed_model(void)
{
	GError *error = NULL;
	ChristmasModel *model = christmas_model_load(MODEL_PATH, &error);
	const ChristmasAnchor *top;
	const ChristmasAnchor *root;
	GStatBuf asset_stat;
	guint i;
	guint light_anchors = 0;
	guint rims = 0;
	guint ornament_anchors = 0;
	gboolean green = FALSE;
	gboolean brown = FALSE;
	gboolean emissive_star = FALSE;
	gboolean red = FALSE;
	gboolean blue = FALSE;

	g_assert_cmpint(g_stat(MODEL_PATH, &asset_stat), ==, 0);
	g_assert_cmpint(asset_stat.st_size, <, 512 * 1024);
	g_assert_no_error(error);
	g_assert_nonnull(model);
	g_assert_cmpuint(model->primitive_count, >=, 12);
	g_assert_cmpuint(model->material_count, >=, 8);
	for (i = 0; i < model->primitive_count; i++)
	{
		const ChristmasPrimitive *primitive = &model->primitives[i];
		guint j;

		g_assert_cmpuint(primitive->vertex_count, >, 0);
		g_assert_cmpuint(primitive->index_count, >, 0);
		g_assert_cmpuint(primitive->index_count % 3, ==, 0);
		if (g_str_equal(primitive->name, "ElfA.057") ||
		    g_str_equal(primitive->name, "ElfB.057"))
		{
			/* A cap across the drink creates long chords on the rim. */
			rims++;
			for (j = 0; j < primitive->index_count; j++)
			{
				guint next = j % 3 == 2 ? j - 2 : j + 1;
				const gfloat *a = primitive->positions + 3 * primitive->indices[j];
				const gfloat *b = primitive->positions + 3 * primitive->indices[next];

				g_assert_cmpfloat(hypotf(a[0] - b[0], a[2] - b[2]), <, 0.05f);
			}
		}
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
			for (axis = 0; axis < 3; axis++)
				g_assert_true(isfinite(
					primitive->normals[j * 3 + axis]));
		}
		for (j = 0; j < primitive->index_count; j++)
			g_assert_cmpuint(primitive->indices[j], <,
					 primitive->vertex_count);
	}
	for (i = 0; i < model->material_count; i++)
	{
		const ChristmasMaterial *material = &model->materials[i];
		const gfloat *base = material->base_color;
		const gfloat *emissive = material->emissive;

		if (base[1] > base[0] && base[1] > base[2])
			green = TRUE;
		if (base[0] > base[1] && base[0] > base[2])
			brown = TRUE;
		if (emissive[0] > 0.3f && emissive[0] > emissive[2] * 2.0f)
			emissive_star = TRUE;
		if (base[0] > base[1] + 0.25f && base[0] > base[2] + 0.25f)
			red = TRUE;
		if (base[2] > base[0] + 0.2f && base[2] > base[1] + 0.1f)
			blue = TRUE;
	}
	g_assert_cmpuint(rims, ==, 2);
	g_assert_true(green);
	g_assert_true(brown);
	g_assert_true(emissive_star);
	g_assert_true(red);
	g_assert_true(blue);
	g_assert_cmpfloat(model->min[1], >=, -0.3f);
	g_assert_cmpfloat(model->min[1], <=, 0.05f);
	g_assert_cmpfloat(model->max[1], >=, 5.0f);
	g_assert_cmpfloat(model->max[1], <=, 6.5f);
	g_assert_cmpfloat(model->max[0] - model->min[0], >=, 10.0f);
	g_assert_cmpfloat(model->max[0] - model->min[0], <=, 13.0f);
	g_assert_cmpfloat(model->max[2] - model->min[2], >=, 8.0f);
	g_assert_cmpfloat(model->max[2] - model->min[2], <=, 11.0f);
	g_assert_nonnull(christmas_model_find_anchor(model, "LaserLeft"));
	g_assert_nonnull(christmas_model_find_anchor(model, "LaserRight"));
	for (i = 0; i < model->anchor_count; i++)
	{
		const ChristmasAnchor *anchor = &model->anchors[i];

		if (g_str_has_prefix(anchor->name, "LightAnchor_"))
		{
			light_anchors++;
			g_assert_cmpfloat(anchor->translation[1], >=, 0.3f);
			g_assert_cmpfloat(anchor->translation[1], <=, 3.3f);
		}
		if (g_str_has_prefix(anchor->name, "OrnamentAnchor_"))
		{
			ornament_anchors++;
			g_assert_cmpfloat(anchor->translation[1], >=, 0.3f);
			g_assert_cmpfloat(anchor->translation[1], <=, 3.0f);
		}
	}
	g_assert_cmpuint(light_anchors, >=, 16);
	g_assert_cmpuint(ornament_anchors, >=, 8);
	top = christmas_model_find_anchor(model, "TreeTop");
	g_assert_nonnull(top);
	g_assert_cmpfloat(top->translation[1], >, 2.5);
	root = christmas_model_find_anchor(model, "TreeRoot");
	g_assert_nonnull(root);
	g_assert_cmpfloat(fabsf(root->translation[1]), <, 0.01);
	christmas_model_free(model);
}

static void test_gifts_clear_rotating_branches(void)
{
	GError *error = NULL;
	ChristmasModel *model = christmas_model_load(MODEL_PATH, &error);
	gfloat radius = 0;
	gfloat floor_y = -G_MAXFLOAT;
	gfloat stand_y = G_MAXFLOAT;
	guint gifts = 0;

	g_assert_no_error(error);
	for (guint i = 0; i < model->primitive_count; i++)
	{
		const ChristmasPrimitive *p = &model->primitives[i];

		g_assert_cmpstr(p->name, !=, "Base");
		g_assert_cmpstr(p->name, !=, "Plinth");
		for (guint j = 0; j < p->vertex_count; j++)
		{
			const gfloat *v = &p->positions[j * 3];

			if (g_str_has_prefix(p->name, "Fir"))
				radius = fmaxf(radius, hypotf(v[0], v[2]));
			else if (g_str_equal(p->name, "Boards"))
				floor_y = MAX(floor_y, v[1]);
			else if (g_str_equal(p->name, "Stand"))
				stand_y = MIN(stand_y, v[1]);
		}
	}
	g_assert_cmpfloat(radius, >, 0);
	g_assert_cmpfloat_with_epsilon(stand_y, floor_y, 0.001f);
	for (guint i = 0; i < model->primitive_count; i++)
	{
		const ChristmasPrimitive *p = &model->primitives[i];
		gfloat x = 0;
		gfloat z = 0;
		gfloat distance;
		gfloat bottom = G_MAXFLOAT;

		if (!g_str_has_prefix(p->name, "GiftPaper"))
			continue;
		gifts++;
		for (guint j = 0; j < p->vertex_count; j++)
		{
			x += p->positions[j * 3];
			bottom = MIN(bottom, p->positions[j * 3 + 1]);
			z += p->positions[j * 3 + 2];
		}
		g_assert_cmpfloat_with_epsilon(bottom, floor_y, 0.001f);
		/* The entire box must lie beyond a tangent to the swept circle. */
		distance = hypotf(x, z);
		for (guint j = 0; j < p->vertex_count; j++)
		{
			const gfloat *v = &p->positions[j * 3];

			g_assert_cmpfloat(v[0] * x + v[2] * z, >, radius * distance);
		}
	}
	g_assert_cmpuint(gifts, >, 0);
	christmas_model_free(model);
}

static void test_committed_model_has_no_textures_or_animation(void)
{
	gchar *contents = NULL;
	gsize length = 0;
	static const gchar *forbidden[] = {
		"\"images\"", "\"textures\"", "\"animations\"",
		"\"skins\"", "\"TEXCOORD_0\""
	};
	guint i;
	gboolean loaded;
	const gchar *found;

	loaded = g_file_get_contents(MODEL_PATH, &contents, &length, NULL);
	g_assert_true(loaded);
	for (i = 0; i < G_N_ELEMENTS(forbidden); i++)
	{
		found = g_strstr_len(contents, (gssize) length, forbidden[i]);
		g_assert_null(found);
	}
	g_free(contents);
}

static void test_rejects_missing_file(void)
{
	GError *error = NULL;
	ChristmasModel *model = christmas_model_load(
		"/nonexistent/christmas_santa_dj/missing.glb", &error);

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

static void test_decimal_comma(void)
{
	const char *locales[] = { "fi_FI.UTF-8", "de_DE.UTF-8", "fr_FR.UTF-8" };
	gchar *saved = g_strdup(setlocale(LC_NUMERIC, NULL));
	guint i;

	for (i = 0; i < G_N_ELEMENTS(locales); i++)
		if (setlocale(LC_NUMERIC, locales[i]))
			break;
	if (i == G_N_ELEMENTS(locales))
		g_test_skip("No decimal-comma locale installed");
	else
		test_loads_committed_model();
	setlocale(LC_NUMERIC, saved);
	g_free(saved);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/christmas-tree/gltf/loads-committed-model",
			test_loads_committed_model);
	g_test_add_func("/christmas-tree/gltf/decimal-comma", test_decimal_comma);
	g_test_add_func("/christmas-tree/gltf/gift-clearance",
			test_gifts_clear_rotating_branches);
	g_test_add_func("/christmas-tree/gltf/no-textures-or-animation",
			test_committed_model_has_no_textures_or_animation);
	g_test_add_func("/christmas-tree/gltf/rejects-missing-file",
			test_rejects_missing_file);
	g_test_add_func("/christmas-tree/gltf/rejects-corrupt-file",
			test_rejects_corrupt_file);
	return g_test_run();
}
