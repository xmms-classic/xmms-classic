/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "scene_effects.h"

#include <math.h>
#include <string.h>

static const gfloat light_palette[][3] = {
	{ 1.00f, 0.18f, 0.12f },
	{ 1.00f, 0.72f, 0.22f },
	{ 0.25f, 0.55f, 1.00f },
	{ 0.25f, 0.90f, 0.45f },
	{ 1.00f, 0.90f, 0.75f }
};

void christmas_effects_init(ChristmasEffects *effects,
			    const ChristmasModel *model)
{
	GRand *random;
	guint i;
	guint count = 0;
	gfloat min_x = -2.4f;
	gfloat max_x = 2.4f;
	gfloat min_z = -2.0f;
	gfloat max_z = 2.2f;
	gfloat min_y = 0.0f;
	gfloat max_y = 4.2f;

	if (!effects)
		return;
	memset(effects, 0, sizeof (*effects));
	if (model)
	{
		min_x = model->min[0] - 1.2f;
		max_x = model->max[0] + 1.2f;
		min_z = model->min[2] - 0.8f;
		max_z = model->max[2] + 1.0f;
		min_y = model->min[1] - 2.0f;
		max_y = model->max[1] + 1.6f;
		for (i = 0; i < model->anchor_count; i++)
			if (g_str_has_prefix(model->anchors[i].name,
					     "LightAnchor_"))
				count++;
	}
	effects->snowflake_count = CHRISTMAS_SNOWFLAKE_COUNT;
	effects->snowflakes =
		g_new0(ChristmasSnowflake, effects->snowflake_count);
	effects->snow_vertices = g_new0(
		gfloat, (gsize) effects->snowflake_count *
				CHRISTMAS_SNOW_VERTICES_PER_FLAKE *
				CHRISTMAS_SNOW_FLOATS_PER_VERTEX);
	random = g_rand_new_with_seed(0x0c47f1a5u);
	for (i = 0; i < effects->snowflake_count; i++)
	{
		ChristmasSnowflake *flake = &effects->snowflakes[i];

		flake->base_x = min_x +
			g_rand_double_range(random, 0.0, 1.0) *
				(max_x - min_x);
		flake->base_z = min_z +
			g_rand_double_range(random, 0.0, 1.0) *
				(max_z - min_z);
		flake->top_y = max_y;
		flake->fall_range = max_y - min_y;
		flake->speed = 0.21f +
			(gfloat) g_rand_double_range(random, 0.0, 0.39);
		flake->size = (gfloat) g_rand_double_range(random, 0.011, 0.030);
		flake->phase = (gfloat) g_rand_double_range(random, 0.0,
							      G_PI * 2.0);
	}
	g_rand_free(random);
	effects->light_count = count;
	if (count == 0)
		return;
	effects->lights = g_new0(ChristmasLight, count);
	count = 0;
	for (i = 0; i < model->anchor_count; i++)
	{
		const ChristmasAnchor *anchor = &model->anchors[i];
		ChristmasLight *light;
		guint palette_index;

		if (!g_str_has_prefix(anchor->name, "LightAnchor_"))
			continue;
		light = &effects->lights[count];
		memcpy(light->position, anchor->translation,
		       sizeof (light->position));
		palette_index = count % G_N_ELEMENTS(light_palette);
		memcpy(light->color, light_palette[palette_index],
		       sizeof (light->color));
		light->phase = (gfloat) count * 2.399f;
		light->scale = 0.22f;
		count++;
	}
}

void christmas_effects_free(ChristmasEffects *effects)
{
	if (!effects)
		return;
	g_free(effects->snowflakes);
	g_free(effects->snow_vertices);
	g_free(effects->lights);
	memset(effects, 0, sizeof (*effects));
}

static void append_vertex(gfloat *vertex, gfloat x, gfloat y, gfloat z,
			  gfloat u, gfloat v)
{
	vertex[0] = x;
	vertex[1] = y;
	vertex[2] = z;
	vertex[3] = u;
	vertex[4] = v;
	vertex[5] = 1.0f;
}

void christmas_effects_update(ChristmasEffects *effects,
			      const ChristmasAudioAnalysis *animation)
{
	guint i;
	gfloat time;

	if (!effects || !animation)
		return;
	time = animation->time;
	for (i = 0; i < effects->snowflake_count; i++)
	{
		const ChristmasSnowflake *flake = &effects->snowflakes[i];
		gfloat fall = time * flake->speed;
		gfloat y = flake->top_y -
			fmodf(fall + flake->phase * flake->fall_range,
			      flake->fall_range);
		gfloat x = flake->base_x +
			sinf(time * 0.7f + flake->phase) * 0.22f;
		gfloat z = flake->base_z +
			cosf(time * 0.5f + flake->phase) * 0.08f;
		gfloat size = flake->size;
		gfloat *vertex = &effects->snow_vertices[
			i * CHRISTMAS_SNOW_VERTICES_PER_FLAKE *
			CHRISTMAS_SNOW_FLOATS_PER_VERTEX];

		append_vertex(&vertex[0], x - size, y - size, z, -1, -1);
		append_vertex(&vertex[6], x + size, y - size, z, 1, -1);
		append_vertex(&vertex[12], x + size, y + size, z, 1, 1);
		append_vertex(&vertex[18], x - size, y - size, z, -1, -1);
		append_vertex(&vertex[24], x + size, y + size, z, 1, 1);
		append_vertex(&vertex[30], x - size, y + size, z, -1, 1);
	}
	for (i = 0; i < effects->light_count; i++)
	{
		ChristmasLight *light = &effects->lights[i];
		gfloat twinkle = 0.5f + 0.5f * sinf(time * 2.2f + light->phase);
		gfloat chase = 0.5f + 0.5f * cosf(5.0f * light->position[1] -
						  time * 4.0f);
		gfloat intensity = 0.38f + 0.32f * twinkle +
			animation->mid * chase + animation->treble * twinkle +
			0.42f * animation->beat_surge;

		light->intensity = CLAMP(intensity, 0.0f, 1.5f);
	}
}
