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

static vec3 eye = { 1.85f, 3.25f, 8.78f };

void christmas_scene_matrix(gfloat aspect, mat4 mvp)
{
	vec3 center = { 1.85f, 2.14f, 0.0f };
	vec3 up = { 0.0f, 1.0f, 0.0f };
	gfloat vfov = glm_rad(42.0f);
	mat4 projection, view;

	if (aspect < 4.0f / 3.0f)
		vfov = 2.0f * atanf(tanf(vfov * 0.5f) * (4.0f / 3.0f / aspect));
	glm_perspective(vfov, aspect, 2.0f, 16.0f, projection);
	glm_lookat(eye, center, up, view);
	glm_mat4_mul(projection, view, mvp);
}

static void moonwalk(ChristmasCast *cast, gfloat time, gfloat bounce)
{
	const gfloat run = 4.5f;
	gfloat t = fmodf(time, 36) - 9;
	gfloat enter = glm_smoothstep(-0.85f, 0, t);
	gfloat turn = glm_smoothstep(run, run + 0.7f, t);
	gfloat leave = glm_smoothstep(2 * run + 0.7f, 2 * run + 1.55f, t);
	gfloat distance = CLAMP(t / run, 0, 1) -
		CLAMP((t - run - 0.7f) / run, 0, 1);
	gfloat yaw = 0.45f + 2.33f * enter - 2.64f * turn + 0.31f * leave;
	gfloat walk = enter - leave;
	gfloat phase = 9 * (t < run ? distance : 1 - distance) * G_PI * 2;
	mat4 root;

	glm_vec3_copy((vec3) { 4.52f - 5.46f * distance, 0,
				1.64f + 0.69f * walk }, cast->dancer);
	glm_translate_make(root, cast->dancer);
	glm_rotate_y(root, yaw, root);
	glm_translate(root, (vec3) { -4.27f, 0, -1.69f });
	glm_translate_to(root, (vec3) { 0, bounce + 0.026f * walk * fabsf(sinf(phase)), 0 },
			 cast->elf_b);
	glm_rotate_at(cast->elf_b, (vec3) { 4.27f, 0.45f, 1.69f },
		      0.065f * sinf(time * 4) - 0.12f * walk, (vec3) { 0, 0, 1 });

	for (guint i = 0; i < 2; i++)
	{
		gfloat sign = i ? -1 : 1;
		gfloat lift = walk * glm_smoothstep(0, 0.5f, sign * sinf(phase));
		gfloat slide = sign * walk * 0.16f * asinf(cosf(phase)) / G_PI_2;
		vec3 toe = { 4.08f, 0.055f, 1.69f };
		vec3 ankle = { 4.27f, 0.14f, 1.69f }, moved;
		mat4 shoe, sock = GLM_MAT4_IDENTITY_INIT;

		glm_translate_make(shoe, (vec3) { slide, 0, 0 });
		glm_rotate_at(shoe, toe, 0.52f * lift, (vec3) { 0, 0, 1 });
		glm_mat4_mul(root, shoe, cast->step[i]);
		glm_mat4_mulv3(shoe, ankle, 1, moved);
		/* Shear the striped stocking between its fixed hip and moving boot. */
		sock[1][0] = (ankle[0] - moved[0]) / 0.31f;
		sock[1][1] = (0.45f + bounce - moved[1]) / 0.31f;
		sock[3][0] = -0.45f * sock[1][0];
		sock[3][1] = 0.45f * (1 - sock[1][1]) + bounce;
		glm_mat4_mul(root, sock, cast->sock[i]);
	}
}

void christmas_pose(ChristmasCast *cast, const ChristmasAudioAnalysis *audio)
{
	gfloat t = audio->time;
	gfloat sway = sinf(t * 2.6f);
	gfloat beat = audio->beat_surge;
	gfloat scratch = sinf(t * 5.6f + 1.4f * beat);
	vec3 shoulder = { 2.93f, 1.93f, -0.66f };
	vec3 elbow = { 2.43f, 1.81f, -0.48f };

	glm_translate_make(cast->coat, (vec3) { 0, -0.039f * beat, 0 });
	glm_rotate_at(cast->coat, (vec3) { 3.47f, 1.25f, -0.68f },
		      -0.074f * sway, (vec3) { 0, 0, 1 });
	glm_rotate_at(cast->coat, (vec3) { 3.47f, 1.78f, -0.68f },
		      0.095f * sinf(t * 1.7f), (vec3) { 0, 1, 0 });
	glm_mat4_copy(cast->coat, cast->face);
	glm_rotate_at(cast->face, (vec3) { 3.47f, 2.5f, -0.6f },
		      0.13f * beat + 0.035f * sinf(t * 4), (vec3) { 1, 0, 0 });
	glm_mat4_copy(cast->coat, cast->sleeve);
	glm_rotate_at(cast->sleeve, shoulder, 0.16f * scratch, (vec3) { 0, 1, 0 });
	glm_mat4_copy(cast->sleeve, cast->scratch);
	glm_rotate_at(cast->scratch, elbow, -0.36f * scratch, (vec3) { 0, 1, 0 });
	/* Keep the palm on the platter as the shoulder rocks. */
	vec3 palm;
	glm_mat4_mulv3(cast->scratch, (vec3) { 2.75f, 1.56f, 0.06f }, 1, palm);
	glm_rotate_at(cast->scratch, elbow, (palm[1] - 1.56f) * 1.65f,
		      (vec3) { 1, 0, 0 });

	glm_translate_make(cast->boot_a, (vec3) { 0.14f, 0, -0.68f });
	glm_rotate_at(cast->boot_a, (vec3) { 1.68f, 0, 1.78f },
		      -0.43f + 0.14f * sway, (vec3) { 0, 1, 0 });
	glm_translate_to(cast->boot_a, (vec3) { 0, 0.055f * beat, 0 }, cast->elf_a);
	glm_rotate_at(cast->elf_a, (vec3) { 1.68f, 0.45f, 1.78f },
		      0.11f * sinf(t * 3.6f), (vec3) { 0, 0, 1 });
	moonwalk(cast, t, 0.038f * beat);
}

static void aim_spot(ChristmasEffects *effects, guint index, gfloat dt,
		     const ChristmasAudioAnalysis *audio)
{
	ChristmasSpot *spot = &effects->spots[index];
	gfloat t = effects->sweep;
	gfloat side = index < 2 ? -1 : 1;
	gfloat phase = t * 1.36f + index * 2.1f;
	gfloat swing = sinf(phase);
	guint cue = (audio->beat_count / 8) % 4;
	gfloat x = 1.85f + 3.4f * swing;
	gfloat z = 1.5f + 1.2f * cosf(phase * 0.72f);
	gfloat response = 4;
	vec3 direction, across, toward_eye;

	if (!audio->idle && cue == 1)
		x = 1.85f - side * (2.05f + 1.65f * swing);
	else if (!audio->idle && cue == 2)
	{
		x = 1.85f + 2.5f * sinf(t);
		z = 1.85f;
	}
	else if (!audio->idle && cue == 3)
	{
		x = 1.85f + ((audio->beat_count + index) % 2 ? 3.1f : -3.1f);
		response = 18;
	}
	glm_vec3_lerp(spot->target, (vec3) { x, 0.018f, z },
		      1 - expf(-dt * response), spot->target);
	glm_vec3_sub(spot->target, spot->pivot, direction);
	glm_vec3_normalize(direction);
	glm_rotate_atm(spot->yoke, spot->pivot, atan2f(direction[0], direction[2]),
		       (vec3) { 0, 1, 0 });
	glm_mat4_copy(spot->yoke, spot->head);
	glm_rotate_at(spot->head, spot->pivot, -acosf(-direction[1]), (vec3) { 1, 0, 0 });
	glm_vec3_scale(direction, 0.26f, spot->lens);
	glm_vec3_add(spot->pivot, spot->lens, spot->lens);
	spot->power = 0.42f + 0.17f * swing + 0.52f * audio->energy +
		0.47f * audio->beat_surge;
	if (effects->strobe && cue == 3 && audio->beat_count % 4 == 0 && audio->beat > 0.73f)
		spot->power += 0.75f;

	glm_vec3_sub(spot->target, spot->lens, direction);
	glm_vec3_sub(eye, spot->lens, toward_eye);
	glm_vec3_crossn(direction, toward_eye, across);
	glm_mat4_identity(spot->beam);
	glm_vec3_scale(across, 0.79f, spot->beam[0]);
	glm_vec3_scale(direction, 0.5f, spot->beam[1]);
	glm_vec3_center(spot->lens, spot->target, spot->beam[3]);
	glm_translate_make(spot->footprint, spot->target);
	glm_rotate_x(spot->footprint, G_PI_2, spot->footprint);
	glm_scale(spot->footprint, (vec3) { 1.18f, 0.91f, 1 });
}

static vec3 cue_elbow = { 4.4f, 1.95f, -0.39f };
static vec3 cue_palm = { 4.15f, 2.58f, -0.32f };

void christmas_cue_arm(mat4 arm, mat4 coat, const ChristmasAudioAnalysis *audio)
{
	vec3 pivot, forearm;
	gfloat radius, pitch, cue;

	/* Follow the jacket at the elbow, but keep the fingers on the vinyl. */
	glm_mat4_mulv3(coat, cue_elbow, 1, pivot);
	glm_vec3_sub(cue_palm, cue_elbow, forearm);
	radius = hypotf(forearm[1], forearm[2]);
	pitch = acosf(CLAMP((1.61f - pivot[1]) / radius, -1, 1)) -
		atan2f(forearm[2], forearm[1]);
	cue = (0.035f + 0.14f * audio->energy) * sinf(3.2f * audio->time);
	glm_translate_make(arm, pivot);
	glm_rotate_y(arm, cue, arm);
	glm_rotate_x(arm, pitch, arm);
	glm_translate(arm, (vec3) { -cue_elbow[0], -cue_elbow[1], -cue_elbow[2] });
}

void christmas_pipe_update(ChristmasPipe *pose, gboolean enabled,
			   gfloat time, mat4 view)
{
	vec3 hand;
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

	glm_vec3_sub(cue_palm, cue_elbow, resting);
	glm_vec3_sub(grip, cue_elbow, raised);
	glm_vec3_cross(resting, raised, axis);
	glm_rotate_atm(rotation, cue_elbow, reach * glm_vec3_angle(resting, raised), axis);
	glm_mat4_mul(view, rotation, pose->arm);
	glm_mat4_mulv3(rotation, cue_palm, 1, hand);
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
	static const gchar *names[] = { "LaserLeft", "Rig1", "Rig2", "LaserRight" };
	static const vec3 colors[] = {
		{ 0.025f, 0.72f, 1 }, { 1, 0.08f, 0.48f },
		{ 0.25f, 0.32f, 1 }, { 1, 0.12f, 0.34f }
	};
	for (i = 0; i < CHRISTMAS_HEADS && model; i++)
	{
		const ChristmasAnchor *anchor = christmas_model_find_anchor(model, names[i]);
		ChristmasSpot *spot = &effects->spots[i];

		if (anchor)
			memcpy(spot->pivot, anchor->translation, sizeof (vec3));
		memcpy(spot->color, colors[i], sizeof (vec3));
		glm_vec3_copy((vec3) { 5.2f - i * 2.22f, 0.018f, 1.7f }, spot->target);
	}
	if (model)
	{
		for (i = 0; i < model->anchor_count; i++)
			if (g_str_has_prefix(model->anchors[i].name,
					     "LightAnchor_"))
				count++;
	}
	effects->snowflake_count = CHRISTMAS_SNOWFLAKE_COUNT;
	effects->active_snowflakes = effects->snowflake_count;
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
	effects->active_lights = count;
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
	christmas_effects_update_quality(effects, animation,
					 CHRISTMAS_QUALITY_FULL);
}

void christmas_effects_update_quality(ChristmasEffects *effects,
				      const ChristmasAudioAnalysis *animation,
				      ChristmasRenderQuality quality)
{
	guint i;
	gfloat time, dt;

	if (!effects || !animation)
		return;
	effects->quality = quality;
	effects->active_snowflakes = christmas_render_quality_count(
		quality, effects->snowflake_count);
	effects->active_lights = christmas_render_quality_count(
		quality, effects->light_count);
	time = animation->time;
	dt = CLAMP(animation->time - effects->last_time, 0, 0.25);
	effects->sweep += dt * (0.58f + animation->energy + 1.25f * animation->beat_surge);
	for (i = 0; i < CHRISTMAS_HEADS; i++)
		aim_spot(effects, i, dt, animation);
	effects->last_time = animation->time;
	for (i = 0; i < effects->active_snowflakes; i++)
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
	for (i = 0; i < effects->active_lights; i++)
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
