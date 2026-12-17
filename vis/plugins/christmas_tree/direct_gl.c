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

#include <cglm/cglm.h>

#include "gl_helpers.h"
#include "scene_effects.h"
#include "shaders.h"

#define REFERENCE_ASPECT (4.0f / 3.0f)

static GLuint scene_program;
static GLint mvp_location;
static GLint angle_location;
static GLint metal_location;
static GLint snow_base_location;
static GLint sprite_location;
static GLint sky_clock_location;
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
	angle_location = glGetUniformLocation(scene_program, "angle");
	metal_location = glGetUniformLocation(scene_program, "metal");
	snow_base_location = glGetUniformLocation(scene_program, "snow_base");
	sprite_location = glGetUniformLocation(scene_program, "sprite");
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
	sky_clock_location = glGetUniformLocation(sky_program, "clock_phase");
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

static void draw_sky(gfloat aspect, gfloat time)
{
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glUseProgram(sky_program);
	glUniform1f(sky_clock_location, time * 0.16f);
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

static void scene_matrix(gfloat aspect, mat4 mvp)
{
	vec3 eye = { 0.0f, 2.55f, 6.25f };
	vec3 center = { 0.0f, 1.49f, 0.0f };
	vec3 up = { 0.0f, 1.0f, 0.0f };
	gfloat vfov = glm_rad(45.0f);
	mat4 projection;
	mat4 view;

	if (aspect < REFERENCE_ASPECT)
		vfov = 2.0f * atanf(tanf(vfov * 0.5f) *
				    (REFERENCE_ASPECT / aspect));
	/* Fit the snowfall volume so 16-bit depth buffers resolve the trim. */
	glm_perspective(vfov, aspect, 2.0f, 12.0f, projection);
	glm_lookat(eye, center, up, view);
	glm_mat4_mul(projection, view, mvp);
}

static gfloat ornament_glow(const ChristmasGpuMesh *gpu,
			     const ChristmasAudioAnalysis *audio)
{
	gfloat height = gpu->pivot[1];
	gfloat band = height < 1.4f ? audio->bass :
		(height < 2.4f ? audio->mid : audio->treble);
	gfloat wave = 0.5f + 0.5f * sinf(audio->time * 3.0f + gpu->phase);

	return 0.08f + 0.13f * wave + band * (0.4f + wave) +
		0.32f * audio->beat_surge;
}

static void draw_scene_meshes(const ChristmasModel *model, mat4 view,
			      mat4 tree, gfloat angle,
			      const ChristmasAudioAnalysis *audio)
{
	guint i;

	glUniform1i(sprite_location, 0);
	for (i = 0; i < gpu_primitive_count; i++)
	{
		const ChristmasGpuMesh *gpu = &gpu_primitives[i];
		const ChristmasMaterial *material = &model->materials[
			gpu->material_index < model->material_count ?
			gpu->material_index : 0];
		gfloat glow = gpu->ornament ? ornament_glow(gpu, audio) * 0.55f : 0;
		gfloat boost = gpu->star ? 1.0f + audio->star_pulse : 1.0f;
		gfloat emissive[3];
		guint j;

		for (j = 0; j < 3; j++)
			emissive[j] = material->emissive[j] * boost +
				material->base_color[j] * glow;
		glUniform1f(angle_location, gpu->fixed ? 0 : angle);
		glUniform1f(metal_location, material->metallic);
		glUniform1i(snow_base_location, gpu->snow_base);
		glUniform4fv(base_color_location, 1, material->base_color);
		glUniform3fv(emissive_location, 1, emissive);
		glUniformMatrix4fv(mvp_location, 1, GL_FALSE,
				   gpu->fixed ? &view[0][0] : &tree[0][0]);
		christmas_gl_draw_primitive(gpu, position_location, normal_location);
	}
}

static void draw_glow(mat4 view, vec3 position, const gfloat *color,
		      gfloat size, gfloat intensity)
{
	mat4 model;

	glm_translate_make(model, position);
	glm_scale_uni(model, size);
	glUniform4f(base_color_location, 0, 0, 0, intensity);
	glUniform3f(emissive_location, color[0] * intensity,
		    color[1] * intensity, color[2] * intensity);
	christmas_gl_draw_transformed(&bulb_gpu, view, model, mvp_location,
				      position_location, normal_location);
}

static void draw_lights(const ChristmasModel *model, mat4 view, mat4 rotation,
			const ChristmasAudioAnalysis *audio)
{
	guint i;

	glUniform1i(sprite_location, 2);
	glBlendFunc(GL_ONE, GL_ONE);
	for (i = 0; i < effects.light_count; i++)
	{
		ChristmasLight *light = &effects.lights[i];
		vec3 position;

		glm_mat4_mulv3(rotation, light->position, 1, position);
		draw_glow(view, position, light->color, light->scale,
			  light->intensity);
	}
	for (i = 0; i < gpu_primitive_count; i++)
	{
		ChristmasGpuMesh *gpu = &gpu_primitives[i];
		vec3 position;

		if (gpu->star)
		{
			vec3 gold = { 1.0f, 0.63f, 0.12f };
			gfloat pulse = audio->star_pulse + 0.4f * audio->beat_surge;

			glm_vec3_copy(gpu->pivot, position);
			position[2] += 0.14f;
			draw_glow(view, position, gold, 0.58f + 0.38f * pulse,
				  0.52f + pulse);
		}
		else if (gpu->ornament && gpu->material_index < model->material_count)
		{
			const gfloat *color = model->materials[gpu->material_index].base_color;

			glm_mat4_mulv3(rotation, gpu->pivot, 1, position);
			position[2] += 0.11f;
			draw_glow(view, position, color, 0.29f, ornament_glow(gpu, audio));
		}
	}
}

static void draw_snow(mat4 base_mvp)
{
	gfloat base_color[4] = { 0.86f, 0.92f, 1.0f, 1.0f };


	glUniform1i(sprite_location, 1);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUniform4fv(base_color_location, 1, base_color);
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
	mat4 rotation;
	mat4 tree;
	gfloat angle;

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
	draw_sky(aspect, animation->time);
	scene_matrix(aspect, mvp);
	angle = animation->time * 0.16f;
	glm_rotate_make(rotation, angle, (vec3) { 0, 1, 0 });
	glm_mat4_mul(mvp, rotation, tree);
	glEnable(GL_DEPTH_TEST);
	glUseProgram(scene_program);
	draw_scene_meshes(model, mvp, tree, angle, animation);
	glDepthMask(GL_FALSE);
	glEnable(GL_BLEND);
	draw_lights(model, mvp, rotation, animation);
	draw_snow(mvp);
	glDisable(GL_BLEND);
	glDepthMask(GL_TRUE);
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
