/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <math.h>
#include <string.h>

#include "audio_analysis.h"
#include "gltf_loader.h"
#include "scene_effects.h"

#ifndef MODEL_PATH
#define MODEL_PATH \
	"../vis/plugins/christmas_tree/assets/christmas_tree.glb"
#endif

static void test_procedural_lights_and_snow(void)
{
	GError *error = NULL;
	ChristmasModel *model = christmas_model_load(MODEL_PATH, &error);
	ChristmasAudioAnalysis animation;
	ChristmasEffects effects;
	gint16 bins[CHRISTMAS_AUDIO_BINS] = { 0 };
	guint i;
	gfloat first_y;

	g_assert_no_error(error);
	g_assert_nonnull(model);
	christmas_effects_init(&effects, model);
	g_assert_cmpuint(effects.light_count, ==, 24);
	g_assert_cmpuint(effects.snowflake_count, ==,
			 CHRISTMAS_SNOWFLAKE_COUNT);
	for (i = 0; i < effects.light_count; i++)
	{
		const ChristmasLight *light = &effects.lights[i];
		gchar *name = g_strdup_printf("LightAnchor_%02u", i);
		const ChristmasAnchor *anchor =
			christmas_model_find_anchor(model, name);

		g_assert_nonnull(anchor);
		g_assert_cmpfloat(light->position[0], ==,
				  anchor->translation[0]);
		g_assert_cmpfloat(light->position[1], ==,
				  anchor->translation[1]);
		g_assert_cmpfloat(light->position[2], ==,
				  anchor->translation[2]);
		g_free(name);
	}
	christmas_audio_analysis_init(&animation);
	christmas_effects_update(&effects, &animation);
	first_y = effects.snow_vertices[1];
	christmas_audio_analysis_update(&animation, bins,
					CHRISTMAS_AUDIO_BINS, TRUE,
					1.0 / 60.0);
	for (i = 0; i < 30; i++)
	{
		christmas_audio_analysis_update(&animation, bins,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
		christmas_effects_update(&effects, &animation);
	}
	g_assert_cmpfloat(first_y, !=, effects.snow_vertices[1]);
	for (i = 0; i < effects.snowflake_count *
			CHRISTMAS_SNOW_VERTICES_PER_FLAKE *
			CHRISTMAS_SNOW_FLOATS_PER_VERTEX; i++)
		g_assert_true(isfinite(effects.snow_vertices[i]));
	for (i = 0; i < effects.light_count; i++)
	{
		g_assert_true(isfinite(effects.lights[i].intensity));
		g_assert_cmpfloat(effects.lights[i].intensity, >=, 0.0f);
		g_assert_cmpfloat(effects.lights[i].intensity, <=, 1.5f);
	}
	christmas_effects_free(&effects);
	christmas_model_free(model);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/christmas-tree/effects/procedural-elements",
			test_procedural_lights_and_snow);
	return g_test_run();
}
