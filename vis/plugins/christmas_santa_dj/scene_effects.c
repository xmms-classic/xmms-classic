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

void christmas_scene_matrix(gfloat aspect, mat4 mvp)
{
	vec3 eye = { 1.78f, 3.02f, 7.9f };
	vec3 center = { 1.78f, 1.87f, 0.0f };
	vec3 up = { 0.0f, 1.0f, 0.0f };
	gfloat vfov = glm_rad(42.0f);
	mat4 projection, view;

	if (aspect < 4.0f / 3.0f)
		vfov = 2.0f * atanf(tanf(vfov * 0.5f) * (4.0f / 3.0f / aspect));
	glm_perspective(vfov, aspect, 2.0f, 16.0f, projection);
	glm_lookat(eye, center, up, view);
	glm_mat4_mul(projection, view, mvp);
}

void christmas_pipe_update(ChristmasPipe *pose, gboolean enabled,
			   gfloat time, mat4 view)
{
	vec3 elbow = { 4.4f, 1.95f, -0.39f };
	vec3 hand = { 4.15f, 2.58f, -0.32f };
	vec3 grip = { 3.99f, 2.08f, 0.1385f };
	vec3 axis, resting, raised;
	mat4 rotation;
	gfloat phase, reach;

	pose->count = 0;
	if (!pose->enabled)
		pose->start = time;
	pose->enabled = enabled;
	if (!enabled)
		return;
	phase = fmodf(time - pose->start, 12.0f);
	reach = glm_smoothstep(1.5f, 2.5f, phase) - glm_smoothstep(3.9f, 5.1f, phase);
	pose->ember = glm_smoothstep(2.5f, 3.3f, phase) - glm_smoothstep(3.7f, 4.4f, phase);

	glm_vec3_sub(hand, elbow, resting);
	glm_vec3_sub(grip, elbow, raised);
	glm_vec3_cross(resting, raised, axis);
	glm_rotate_atm(rotation, elbow, reach * glm_vec3_angle(resting, raised), axis);
	glm_mat4_mul(view, rotation, pose->arm);
	glm_mat4_mulv3(rotation, hand, 1, hand);
	glm_translate_to(view, hand, pose->pipe);
	glm_rotate(pose->pipe, -1.45f * (1 - reach), (vec3) { 0, 0, 1 });
	glm_rotate(pose->pipe, 3.6f * reach * (1 - reach), (vec3) { 0, 1, 0 });
	glm_translate(pose->pipe, (vec3) { -grip[0], -grip[1], -grip[2] });

	for (guint i = 0; i < G_N_ELEMENTS(pose->clouds); i++)
	{
		gfloat age = (phase - 4.35f - 0.42f * i) / 2.8f;
		ChristmasPuff *cloud;
		gfloat size;

		if (age < 0 || age >= 1)
			continue;
		cloud = &pose->clouds[pose->count++];
		size = 0.065f + 0.46f * age;
		glm_translate_to(view, (vec3) {
			3.47f - 1.65f * age + 0.1f * sinf(9 * age + i) * age,
			2.175f + 1.25f * age * age + 0.16f * age,
			0.06f + 0.85f * age }, cloud->matrix);
		glm_scale_uni(cloud->matrix, size);
		cloud->opacity = 0.85f * glm_smoothstep(0, 0.07f, age) *
			(1 - glm_smoothstep(0.42f, 1, age));
	}
}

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

	if (!effects)
		return;
	memset(effects, 0, sizeof (*effects));
	if (model)
	{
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

		/* Keep the entire drift beyond the window at z = -3. */
		flake->base_x = g_rand_double_range(random, -3.7, 2.5);
		flake->base_z = g_rand_double_range(random, -5.5, -3.4);
		flake->top_y = 5.3f;
		flake->fall_range = 5.3f;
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
