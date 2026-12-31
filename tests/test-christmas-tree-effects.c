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
#include "placeholder.h"
#include "render_quality.h"
#include "scene_effects.h"

#ifndef MODEL_PATH
#define MODEL_PATH \
	"../vis/plugins/christmas_santa_dj/assets/christmas_santa_dj.glb"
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
	for (i = 0; i < effects.snowflake_count; i++)
	{
		guint offset = i * CHRISTMAS_SNOW_VERTICES_PER_FLAKE *
			CHRISTMAS_SNOW_FLOATS_PER_VERTEX;

		g_assert_cmpfloat(effects.snow_vertices[offset + 2], <, -3.0f);
	}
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

static void test_music_changes_lights_without_moving_snow(void)
{
	GError *error = NULL;
	ChristmasModel *model = christmas_model_load(MODEL_PATH, &error);
	ChristmasEffects effects;
	ChristmasAudioAnalysis audio = { .time = 120.0f };
	gint16 bins[CHRISTMAS_AUDIO_BINS] = { 0 };
	gfloat intensity;
	gfloat y;
	guint i;

	g_assert_no_error(error);
	christmas_effects_init(&effects, model);
	christmas_effects_update(&effects, &audio);
	intensity = effects.lights[0].intensity;
	y = effects.snow_vertices[1];
	for (i = 0; i < 40; i++)
	{
		gfloat next;
		gfloat distance;
		const ChristmasSnowflake *flake = &effects.snowflakes[0];

		bins[2] = i < 5 ? 24000 : 0;
		christmas_audio_analysis_update(&audio, bins, G_N_ELEMENTS(bins),
						TRUE, 1.0 / 60.0);
		christmas_effects_update(&effects, &audio);
		if (i == 0)
			g_assert_cmpfloat(effects.lights[0].intensity, >, intensity);
		next = effects.snow_vertices[1];
		distance = y - next;
		if (distance < 0)
			distance += flake->fall_range;
		g_assert_cmpfloat_with_epsilon(distance, flake->speed / 60, 0.0001f);
		y = next;
	}
	christmas_effects_free(&effects);
	christmas_model_free(model);
}

static void test_cue_arm(void)
{
	ChristmasCast cast;
	ChristmasAudioAnalysis audio = { 0 };
	vec3 elbow = { 4.4f, 1.95f, -0.39f };
	vec3 palm = { 4.15f, 2.58f, -0.32f };
	mat4 arm;

	for (guint i = 0; i < 360; i++)
	{
		vec3 sleeve, joint, hand;

		audio.time = i / 10.0;
		audio.energy = i % 2;
		audio.beat_surge = (i / 2) % 2;
		christmas_pose(&cast, &audio);
		christmas_cue_arm(arm, cast.coat, &audio);
		glm_mat4_mulv3(cast.coat, elbow, 1, sleeve);
		glm_mat4_mulv3(arm, elbow, 1, joint);
		glm_mat4_mulv3(arm, palm, 1, hand);
		g_assert_cmpfloat(glm_vec3_distance(sleeve, joint), <, 0.001f);
		g_assert_cmpfloat_with_epsilon(glm_vec3_distance(joint, hand),
					       glm_vec3_distance(elbow, palm), 0.001f);
		g_assert_cmpfloat_with_epsilon(hand[1], 1.61f, 0.001f);
		g_assert_cmpfloat(hypotf(hand[0] - 4.28f, hand[2]), <, 0.39f);
	}
}

static void test_pipe_cycle(void)
{
	ChristmasPipe pose = { 0 };
	mat4 view = GLM_MAT4_IDENTITY_INIT;
	vec3 tip = { 3.47f, 2.175f, 0.008f };
	vec3 position;

	christmas_pipe_update(&pose, FALSE, 10, view);
	g_assert_false(pose.enabled);
	christmas_pipe_update(&pose, TRUE, 20, view);
	glm_mat4_mulv3(pose.pipe, tip, 1, position);
	g_assert_cmpfloat(position[1], >, 2.6f);
	christmas_pipe_update(&pose, TRUE, 23.5f, view);
	glm_mat4_mulv3(pose.pipe, tip, 1, position);
	g_assert_cmpfloat(glm_vec3_distance(position, tip), <, 0.001f);
	g_assert_cmpfloat(pose.ember, >, 0.9f);
	g_assert_cmpuint(pose.count, ==, 0);
	christmas_pipe_update(&pose, TRUE, 25.5f, view);
	g_assert_cmpuint(pose.count, ==, 3);
	g_assert_cmpfloat(pose.clouds[0].matrix[3][1], >, tip[1]);
	christmas_pipe_update(&pose, TRUE, 29, view);
	g_assert_cmpuint(pose.count, ==, 0);
	christmas_pipe_update(&pose, TRUE, 37.5f, view);
	g_assert_cmpuint(pose.count, ==, 3);
	christmas_pipe_update(&pose, FALSE, 37.5f, view);
	g_assert_false(pose.enabled);
	g_assert_cmpuint(pose.count, ==, 0);
}

static void test_moonwalk(void)
{
	ChristmasCast cast;
	ChristmasAudioAnalysis audio = { 0 };
	vec3 home, front = { -1, 0, 0 }, facing, a, b;

	christmas_pose(&cast, &audio);
	glm_vec3_copy(cast.dancer, home);
	audio.time = 10.125;
	christmas_pose(&cast, &audio);
	glm_mat4_mulv3(cast.elf_b, front, 0, facing);
	g_assert_cmpfloat(facing[0], >, 0.75f);
	glm_mat4_mulv3(cast.step[0], (vec3) { 4.27f, 0.14f, 1.69f }, 1, a);
	glm_mat4_mulv3(cast.step[1], (vec3) { 4.27f, 0.14f, 1.69f }, 1, b);
	g_assert_cmpfloat(fabsf(a[1] - b[1]), >, 0.06f);
	audio.time = 14.2;
	christmas_pose(&cast, &audio);
	g_assert_cmpfloat(cast.dancer[0], <, 0);
	glm_mat4_mulv3(cast.elf_b, front, 0, facing);
	g_assert_cmpfloat(facing[0], <, -0.75f);
	audio.time = 20;
	christmas_pose(&cast, &audio);
	g_assert_cmpfloat(glm_vec3_distance(home, cast.dancer), <, 0.001f);
}

static void test_rig(void)
{
	ChristmasModel *model = christmas_model_load(MODEL_PATH, NULL);
	ChristmasEffects effects;
	ChristmasAudioAnalysis audio = { .beat_count = 16 };
	gfloat power;

	g_assert_nonnull(model);
	christmas_effects_init(&effects, model);
	for (guint i = 0; i < 120; i++)
	{
		audio.time += 1.0 / 60;
		christmas_effects_update(&effects, &audio);
	}
	for (guint i = 0; i < CHRISTMAS_HEADS; i++)
	{
		ChristmasSpot *spot = &effects.spots[i];
		vec3 lens, axis, target;

		g_assert_cmpfloat(spot->pivot[1], >, 4);
		glm_vec3_sub(spot->lens, spot->pivot, lens);
		glm_vec3_sub(spot->target, spot->pivot, target);
		glm_mat4_mulv3(spot->head, (vec3) { 0, -0.26f, 0 }, 0, axis);
		g_assert_cmpfloat(glm_vec3_distance(lens, axis), <, 0.001f);
		g_assert_cmpfloat(glm_vec3_angle(lens, target), <, 0.002f);
		g_assert_cmpfloat(glm_vec3_distance(spot->target, effects.spots[0].target), <, 0.01f);
	}
	audio.beat_count = 24;
	audio.beat = 1;
	christmas_effects_update(&effects, &audio);
	power = effects.spots[0].power;
	effects.strobe = TRUE;
	christmas_effects_update(&effects, &audio);
	g_assert_cmpfloat(effects.spots[0].power, >, power);
	christmas_effects_free(&effects);
	christmas_model_free(model);
}

static void test_render_quality_pressure(void)
{
	ChristmasRenderQualityState state;
	guint i;

	christmas_render_quality_init(&state, 16);
	g_assert_cmpint(state.budget_us, ==, 16000);
	for (i = 0; i < CHRISTMAS_QUALITY_ENTER_FRAMES - 1; i++)
		g_assert_cmpint(christmas_render_quality_update(
					&state, 20000, 16000),
				==, CHRISTMAS_QUALITY_FULL);
	g_assert_cmpint(christmas_render_quality_update(&state, 8000, 16000),
			==, CHRISTMAS_QUALITY_FULL);
	for (i = 0; i < CHRISTMAS_QUALITY_ENTER_FRAMES - 1; i++)
		g_assert_cmpint(christmas_render_quality_update(
					&state, 20000, 16000),
				==, CHRISTMAS_QUALITY_FULL);
	g_assert_cmpint(christmas_render_quality_update(&state, 20000, 16000),
			==, CHRISTMAS_QUALITY_REDUCED);
	for (i = 0; i < CHRISTMAS_QUALITY_RECOVER_FRAMES - 1; i++)
		g_assert_cmpint(christmas_render_quality_update(
					&state, 8000, 16000),
				==, CHRISTMAS_QUALITY_REDUCED);
	g_assert_cmpint(christmas_render_quality_update(&state, 12001, 16000),
			==, CHRISTMAS_QUALITY_REDUCED);
	for (i = 0; i < CHRISTMAS_QUALITY_RECOVER_FRAMES - 1; i++)
		g_assert_cmpint(christmas_render_quality_update(
					&state, 8000, 16000),
				==, CHRISTMAS_QUALITY_REDUCED);
	g_assert_cmpint(christmas_render_quality_update(&state, 8000, 16000),
			==, CHRISTMAS_QUALITY_FULL);

	christmas_render_quality_init(&state, 16);
	g_assert_cmpint(christmas_render_quality_update(&state, 8000, -1), ==,
			CHRISTMAS_QUALITY_FULL);
	for (i = 0; i < CHRISTMAS_QUALITY_ENTER_FRAMES; i++)
		g_assert_cmpint(christmas_render_quality_update(
					&state, 8000, 16667),
				==, CHRISTMAS_QUALITY_FULL);
	g_assert_cmpint(christmas_render_quality_update(&state, 8000, 22000),
			==, CHRISTMAS_QUALITY_FULL);
	for (i = 0; i < CHRISTMAS_QUALITY_ENTER_FRAMES - 1; i++)
		g_assert_cmpint(christmas_render_quality_update(
					&state, 8000, 40000),
				==, CHRISTMAS_QUALITY_FULL);
	g_assert_cmpint(christmas_render_quality_update(&state, 8000, 40000),
			==, CHRISTMAS_QUALITY_REDUCED);
	for (i = 0; i < CHRISTMAS_QUALITY_RECOVER_FRAMES - 1; i++)
		g_assert_cmpint(christmas_render_quality_update(
					&state, 8000, 16667),
				==, CHRISTMAS_QUALITY_REDUCED);
	g_assert_cmpint(christmas_render_quality_update(&state, 8000, 16667),
			==, CHRISTMAS_QUALITY_FULL);

	christmas_render_quality_init(&state, 16);
	for (i = 0; i < CHRISTMAS_QUALITY_ENTER_FRAMES - 1; i++)
		christmas_render_quality_update(&state, 8000, 40000);
	g_assert_cmpint(christmas_render_quality_update(&state, 8000, 300000),
			==, CHRISTMAS_QUALITY_FULL);
	g_assert_cmpint(state.slow_frames, ==, 0);
	for (i = 0; i < CHRISTMAS_QUALITY_ENTER_FRAMES - 1; i++)
		g_assert_cmpint(christmas_render_quality_update(
					&state, 8000, 40000),
				==, CHRISTMAS_QUALITY_FULL);

	g_assert_cmpuint(christmas_render_quality_count(
				 CHRISTMAS_QUALITY_FULL, 220), ==, 220);
	g_assert_cmpuint(christmas_render_quality_count(
				 CHRISTMAS_QUALITY_REDUCED, 220), ==, 110);
	g_assert_cmpuint(christmas_render_quality_count(
				 CHRISTMAS_QUALITY_REDUCED, 1), ==, 1);
	g_assert_true(christmas_render_quality_allow_title_upload(
			      CHRISTMAS_QUALITY_FULL, TRUE));
	g_assert_false(christmas_render_quality_allow_title_upload(
			       CHRISTMAS_QUALITY_REDUCED, TRUE));
	g_assert_true(christmas_render_quality_allow_title_upload(
			      CHRISTMAS_QUALITY_REDUCED, FALSE));
	g_assert_cmpstr(christmas_render_quality_name(
				CHRISTMAS_QUALITY_REDUCED), ==, "reduced");
}

static void test_adaptive_effects(void)
{
	ChristmasModel *model = christmas_model_load(MODEL_PATH, NULL);
	ChristmasEffects effects;
	ChristmasAudioAnalysis audio = { 0 };
	gfloat stale_snow;
	gfloat stale_light;
	gfloat first_snow;
	guint full_lights;
	guint reduced_lights;
	guint last_light;

	g_assert_nonnull(model);
	christmas_effects_init(&effects, model);
	full_lights = effects.light_count;
	reduced_lights = christmas_render_quality_count(
		CHRISTMAS_QUALITY_REDUCED, full_lights);
	last_light = full_lights - 1;
	audio.time = 5.0f;
	audio.energy = 0.4f;
	christmas_effects_update_quality(&effects, &audio,
					 CHRISTMAS_QUALITY_FULL);
	g_assert_cmpuint(effects.active_snowflakes, ==,
			 CHRISTMAS_SNOWFLAKE_COUNT);
	g_assert_cmpuint(effects.active_lights, ==, full_lights);
	first_snow = effects.snow_vertices[1];
	stale_snow = effects.snow_vertices[150 * CHRISTMAS_SNOW_VERTICES_PER_FLAKE *
					   CHRISTMAS_SNOW_FLOATS_PER_VERTEX + 1];
	stale_light = effects.lights[last_light].intensity;
	audio.time = 6.0f;
	christmas_effects_update_quality(&effects, &audio,
					 CHRISTMAS_QUALITY_REDUCED);
	g_assert_cmpuint(effects.active_snowflakes, ==,
			 CHRISTMAS_SNOWFLAKE_COUNT / 2);
	g_assert_cmpuint(effects.active_lights, ==, reduced_lights);
	g_assert_cmpint(effects.quality, ==, CHRISTMAS_QUALITY_REDUCED);
	g_assert_cmpfloat(effects.snow_vertices[1], !=, first_snow);
	g_assert_cmpfloat(effects.snow_vertices[150 * CHRISTMAS_SNOW_VERTICES_PER_FLAKE *
					    CHRISTMAS_SNOW_FLOATS_PER_VERTEX + 1],
			  ==, stale_snow);
	g_assert_cmpfloat(effects.lights[last_light].intensity, ==, stale_light);
	audio.time = 7.0f;
	christmas_effects_update_quality(&effects, &audio,
					 CHRISTMAS_QUALITY_FULL);
	g_assert_cmpuint(effects.active_snowflakes, ==,
			 CHRISTMAS_SNOWFLAKE_COUNT);
	g_assert_cmpuint(effects.active_lights, ==, full_lights);
	g_assert_cmpfloat(effects.snow_vertices[150 * CHRISTMAS_SNOW_VERTICES_PER_FLAKE *
					       CHRISTMAS_SNOW_FLOATS_PER_VERTEX + 1],
			  !=, stale_snow);
	g_assert_cmpfloat(effects.lights[last_light].intensity, !=, stale_light);
	christmas_effects_free(&effects);
	christmas_model_free(model);
}

static void test_placeholder_quality_restores_full(void)
{
	const guint width = 320;
	const guint height = 240;
	const guint stride = width * 4;
	guint8 *full = g_malloc0((gsize) stride * height);
	guint8 *reduced = g_malloc0((gsize) stride * height);
	ChristmasAudioAnalysis audio = { .time = 2.0f,
		.bass = 0.5f, .mid = 0.6f, .energy = 0.7f,
		.beat_surge = 0.8f, .star_pulse = 0.5f,
		.light_twinkle = 0.5f };

	christmas_placeholder_fill_quality(full, width, height, stride, &audio,
					   CHRISTMAS_QUALITY_FULL);
	christmas_placeholder_fill_quality(reduced, width, height, stride,
					   &audio, CHRISTMAS_QUALITY_REDUCED);
	g_assert_cmpint(memcmp(full, reduced,
			       (size_t) stride * height), !=, 0);
	christmas_placeholder_fill_quality(reduced, width, height, stride,
					   &audio, CHRISTMAS_QUALITY_FULL);
	g_assert_cmpint(memcmp(full, reduced,
			       (size_t) stride * height), ==, 0);
	g_free(full);
	g_free(reduced);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/christmas-tree/effects/moonwalk", test_moonwalk);
	g_test_add_func("/christmas-tree/effects/rig", test_rig);
	g_test_add_func("/christmas-tree/effects/pipe", test_pipe_cycle);
	g_test_add_func("/christmas-tree/effects/cue-arm", test_cue_arm);
	g_test_add_func("/christmas-tree/effects/procedural-elements",
			test_procedural_lights_and_snow);
	g_test_add_func("/christmas-tree/effects/steady-snow",
			test_music_changes_lights_without_moving_snow);
	g_test_add_func("/christmas-tree/effects/render-quality",
			test_render_quality_pressure);
	g_test_add_func("/christmas-tree/effects/adaptive-effects",
			test_adaptive_effects);
	g_test_add_func("/christmas-tree/effects/placeholder-quality",
			test_placeholder_quality_restores_full);
	return g_test_run();
}
