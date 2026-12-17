/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "direct_gl.h"

#include <epoxy/gl.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#include <cglm/cglm.h>

#include "gl_helpers.h"
#include "scene_effects.h"
#include "shaders.h"

#define REFERENCE_ASPECT (4.0f / 3.0f)

static GLuint scene_program;
static GLint mvp_location;
static GLint base_color_location;
static GLint emissive_location;
static GLint position_location;
static GLint normal_location;
static GLuint sky_program;
static GLint sky_aspect_location;
static GLint sky_position_location;
static GLuint sky_vbo;
static GLuint sky_vao;
static gboolean sky_use_vao;
static ChristmasGpuMesh *gpu_primitives;
static guint gpu_primitive_count;
static ChristmasGpuMesh bulb_gpu;
static ChristmasGpuMesh snow_gpu;
static ChristmasEffects effects;
static gboolean initialized;
static gboolean failed;

static gboolean create_scene_program(void)
{
	ShaderPair sources = christmas_scene_shader_sources();

	scene_program = vis_plugin_gl_link_program(&sources,
						   "Christmas Tree");
	if (!scene_program)
		return FALSE;
	mvp_location = glGetUniformLocation(scene_program, "mvp");
	base_color_location = glGetUniformLocation(scene_program, "base_color");
	emissive_location = glGetUniformLocation(scene_program, "emissive");
	position_location = glGetAttribLocation(scene_program, "position");
	normal_location = glGetAttribLocation(scene_program, "normal");
	return TRUE;
}

static gboolean create_sky_program(void)
{
	ShaderPair sources = christmas_sky_shader_sources();

	sky_program = vis_plugin_gl_link_program(&sources,
						 "Christmas Tree");
	if (!sky_program)
		return FALSE;
	sky_aspect_location = glGetUniformLocation(sky_program, "aspect");
	sky_position_location =
		glGetAttribLocation(sky_program, "position");
	return TRUE;
}

static gboolean initialize_sky(gboolean use_vao)
{
	static const gfloat vertices[] = {
		-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f
	};

	glGenBuffers(1, &sky_vbo);
	glBindBuffer(GL_ARRAY_BUFFER, sky_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof (vertices), vertices,
		     GL_STATIC_DRAW);
	sky_use_vao = use_vao;
	if (use_vao)
	{
		glGenVertexArrays(1, &sky_vao);
		glBindVertexArray(sky_vao);
		glEnableVertexAttribArray((GLuint) sky_position_location);
		glVertexAttribPointer((GLuint) sky_position_location, 2,
				      GL_FLOAT, GL_FALSE, 2 * sizeof (gfloat),
				      (const void *) (uintptr_t) 0);
		glBindVertexArray(0);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	return TRUE;
}

static gboolean initialize(const ChristmasModel *model)
{
	gboolean use_vao;
	guint i;
	guint snow_vertices;

	if (initialized)
		return !failed;
	initialized = TRUE;
	use_vao = !vis_plugin_gl_context_is_gles();
	if (!create_scene_program() || !create_sky_program() ||
	    !initialize_sky(use_vao))
	{
		failed = TRUE;
		return FALSE;
	}
	gpu_primitive_count = model->primitive_count;
	gpu_primitives = g_new0(ChristmasGpuMesh, gpu_primitive_count);
	for (i = 0; i < gpu_primitive_count; i++)
		christmas_gl_upload_primitive(
			&gpu_primitives[i], &model->primitives[i], use_vao,
			position_location, normal_location);
	christmas_effects_init(&effects, model);
	christmas_gl_init_bulb_mesh(&bulb_gpu, use_vao, position_location,
				    normal_location);
	snow_vertices = effects.snowflake_count *
		CHRISTMAS_SNOW_VERTICES_PER_FLAKE;
	christmas_gl_init_snow_mesh(&snow_gpu, snow_vertices,
				    effects.snow_vertices, use_vao,
				    position_location, normal_location);
	return TRUE;
}

static void draw_sky(gfloat aspect)
{
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glUseProgram(sky_program);
	glUniform1f(sky_aspect_location, aspect);
	if (sky_use_vao)
	{
		glBindVertexArray(sky_vao);
	}
	else
	{
		glBindBuffer(GL_ARRAY_BUFFER, sky_vbo);
		glEnableVertexAttribArray((GLuint) sky_position_location);
		glVertexAttribPointer((GLuint) sky_position_location, 2,
				      GL_FLOAT, GL_FALSE, 2 * sizeof (gfloat),
				      (const void *) (uintptr_t) 0);
	}
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	if (sky_use_vao)
	{
		glBindVertexArray(0);
	}
	else
	{
		glDisableVertexAttribArray((GLuint) sky_position_location);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}
	glUseProgram(0);
	glDepthMask(GL_TRUE);
	glEnable(GL_DEPTH_TEST);
}

static void scene_matrix(gfloat aspect,
			 const ChristmasAudioAnalysis *animation, mat4 mvp)
{
	gdouble time = animation ? animation->time : 0.0;
	gfloat drift = animation ? animation->camera_drift : 0.35f;
	gfloat surge = animation ? animation->beat_surge : 0.0f;
	vec3 eye = {
		(gfloat) (sin(time * 0.12) * 0.55 * drift),
		2.0f + (gfloat) (sin(time * 0.17) * 0.16 * drift) +
			0.05f * surge,
		6.2f - 0.18f * surge
	};
	vec3 center = {
		(gfloat) (sin(time * 0.09) * 0.08 * drift),
		1.25f + (gfloat) (sin(time * 0.13) * 0.05 * drift),
		0.0f
	};
	vec3 up = { 0.0f, 1.0f, 0.0f };
	gfloat vfov = glm_rad(45.0f);
	mat4 projection;
	mat4 view;

	if (aspect < REFERENCE_ASPECT)
		vfov = 2.0f * atanf(tanf(vfov * 0.5f) *
				    (REFERENCE_ASPECT / aspect));
	glm_perspective(vfov, aspect, 0.1f, 100.0f, projection);
	glm_lookat(eye, center, up, view);
	glm_mat4_mul(projection, view, mvp);
}

static void draw_scene_meshes(const ChristmasModel *model, mat4 base_mvp,
			      const ChristmasAudioAnalysis *animation)
{
	guint i;

	for (i = 0; i < gpu_primitive_count; i++)
	{
		const ChristmasGpuMesh *gpu = &gpu_primitives[i];
		const ChristmasMaterial *material = &model->materials[0];
		gfloat emissive[3];
		mat4 model_matrix;
		gboolean transformed = FALSE;

		if (gpu->material_index < model->material_count)
			material = &model->materials[gpu->material_index];
		memcpy(emissive, material->emissive, sizeof (emissive));
		if (gpu->star)
		{
			vec3 pivot;
			vec3 neg_pivot;
			vec3 scale;
			mat4 scale_matrix;
			gfloat factor = 1.0f +
				0.18f * animation->star_pulse +
				0.25f * animation->beat_surge;
			gfloat boost = 1.0f +
				0.9f * animation->star_pulse +
				0.6f * animation->beat_surge;

			memcpy(pivot, gpu->pivot, sizeof (pivot));
			glm_vec3_negate_to(pivot, neg_pivot);
			glm_translate_make(model_matrix, pivot);
			scale[0] = scale[1] = scale[2] = factor;
			glm_scale_make(scale_matrix, scale);
			glm_mat4_mul(model_matrix, scale_matrix, model_matrix);
			glm_translate_make(scale_matrix, neg_pivot);
			glm_mat4_mul(model_matrix, scale_matrix, model_matrix);
			emissive[0] *= boost;
			emissive[1] *= boost;
			emissive[2] *= boost;
			transformed = TRUE;
		}
		else if (gpu->ornament)
		{
			vec3 offset = {
				sinf(animation->time * 0.9f + gpu->phase) *
					0.012f *
					(0.4f + animation->camera_drift),
				sinf(animation->time * 1.7f + gpu->phase) *
					(0.012f +
					 0.065f * animation->ornament_bob +
					 0.04f * animation->beat_surge),
				0.0f
			};

			glm_translate_make(model_matrix, offset);
			transformed = TRUE;
		}
		glUniform4fv(base_color_location, 1, material->base_color);
		glUniform3fv(emissive_location, 1, emissive);
		if (transformed)
			christmas_gl_draw_transformed(
				gpu, base_mvp, model_matrix, mvp_location,
				position_location, normal_location);
		else
		{
			glUniformMatrix4fv(mvp_location, 1, GL_FALSE,
					   &base_mvp[0][0]);
			christmas_gl_draw_primitive(
				gpu, position_location, normal_location);
		}
	}
}

static void draw_lights(mat4 base_mvp,
			const ChristmasAudioAnalysis *animation)
{
	guint i;

	for (i = 0; i < effects.light_count; i++)
	{
		const ChristmasLight *light = &effects.lights[i];
		vec3 position;
		vec3 scale;
		mat4 model;
		mat4 scale_matrix;
		gfloat base_color[4];
		gfloat emissive[3];

		memcpy(position, light->position, sizeof (position));
		position[1] += sinf(animation->time * 1.4f + light->phase) *
			0.012f;
		glm_translate_make(model, position);
		scale[0] = scale[1] = scale[2] = light->scale *
			(0.85f + 0.15f * animation->light_twinkle +
			 0.30f * animation->beat_surge);
		glm_scale_make(scale_matrix, scale);
		glm_mat4_mul(model, scale_matrix, model);
		base_color[0] = light->color[0] * 0.35f;
		base_color[1] = light->color[1] * 0.35f;
		base_color[2] = light->color[2] * 0.35f;
		base_color[3] = 1.0f;
		emissive[0] = light->color[0] * light->intensity * 1.2f;
		emissive[1] = light->color[1] * light->intensity * 1.2f;
		emissive[2] = light->color[2] * light->intensity * 1.2f;
		glUniform4fv(base_color_location, 1, base_color);
		glUniform3fv(emissive_location, 1, emissive);
		christmas_gl_draw_transformed(
			&bulb_gpu, base_mvp, model, mvp_location,
			position_location, normal_location);
	}
}

static void draw_snow(mat4 base_mvp)
{
	gfloat base_color[4] = { 0.86f, 0.92f, 1.0f, 1.0f };
	gfloat emissive[3] = { 0.12f, 0.16f, 0.24f };

	glUniform4fv(base_color_location, 1, base_color);
	glUniform3fv(emissive_location, 1, emissive);
	glUniformMatrix4fv(mvp_location, 1, GL_FALSE, &base_mvp[0][0]);
	christmas_gl_draw_primitive(&snow_gpu, position_location,
				    normal_location);
}

void christmas_direct_gl_render(const ChristmasModel *model,
				const ChristmasAudioAnalysis *animation)
{
	GLint viewport[4];
	gfloat aspect;
	mat4 mvp = GLM_MAT4_IDENTITY_INIT;
	guint snow_floats;

	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	glDepthMask(GL_TRUE);
	glClearColor(0.01f, 0.02f, 0.06f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glGetIntegerv(GL_VIEWPORT, viewport);
	if (viewport[2] <= 0 || viewport[3] <= 0)
		return;
	aspect = (gfloat) viewport[2] / (gfloat) viewport[3];
	if (!model || !animation || !initialize(model))
		return;
	christmas_effects_update(&effects, animation);
	snow_floats = effects.snowflake_count *
		CHRISTMAS_SNOW_VERTICES_PER_FLAKE *
		CHRISTMAS_SNOW_FLOATS_PER_VERTEX;
	christmas_gl_update_snow_mesh(&snow_gpu, effects.snow_vertices,
				      snow_floats);
	draw_sky(aspect);
	scene_matrix(aspect, animation, mvp);
	glEnable(GL_DEPTH_TEST);
	glUseProgram(scene_program);
	draw_scene_meshes(model, mvp, animation);
	draw_lights(mvp, animation);
	draw_snow(mvp);
	glBindVertexArray(0);
	glUseProgram(0);
}

void christmas_direct_gl_cleanup(void)
{
	guint i;

	if (gpu_primitives)
	{
		for (i = 0; i < gpu_primitive_count; i++)
			christmas_gl_delete_primitive(&gpu_primitives[i]);
		g_free(gpu_primitives);
	}
	gpu_primitives = NULL;
	gpu_primitive_count = 0;
	christmas_gl_delete_primitive(&bulb_gpu);
	christmas_gl_delete_primitive(&snow_gpu);
	christmas_effects_free(&effects);
	if (sky_vao)
		glDeleteVertexArrays(1, &sky_vao);
	sky_vao = 0;
	if (sky_vbo)
		glDeleteBuffers(1, &sky_vbo);
	sky_vbo = 0;
	sky_use_vao = FALSE;
	if (sky_program)
		glDeleteProgram(sky_program);
	sky_program = 0;
	if (scene_program)
		glDeleteProgram(scene_program);
	scene_program = 0;
	initialized = FALSE;
	failed = FALSE;
}
