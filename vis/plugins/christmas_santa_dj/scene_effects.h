/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_SCENE_EFFECTS_H
#define CHRISTMAS_TREE_SCENE_EFFECTS_H

#include "audio_analysis.h"
#include "gltf_loader.h"
#include "render_quality.h"
#include <cglm/cglm.h>

#define CHRISTMAS_HEADS 4

typedef struct
{
	vec3 pivot, lens, target, color;
	mat4 yoke, head, beam, footprint;
	gfloat power;
} ChristmasSpot;

typedef struct
{
	mat4 coat, face, sleeve, scratch;
	mat4 elf_a, boot_a, elf_b, step[2], sock[2];
	vec3 dancer;
} ChristmasCast;

void christmas_pose(ChristmasCast *cast, const ChristmasAudioAnalysis *audio);
void christmas_cue_arm(mat4 arm, mat4 coat, const ChristmasAudioAnalysis *audio);

typedef struct
{
	mat4 matrix;
	gfloat opacity;
} ChristmasPuff;

typedef struct
{
	gboolean enabled;
	gfloat start;
	mat4 arm;
	mat4 pipe;
	gfloat ember;
	ChristmasPuff clouds[3];
	guint count;
} ChristmasPipe;

void christmas_pipe_update(ChristmasPipe *pose, gboolean enabled,
			   gfloat time, mat4 view);
void christmas_scene_matrix(gfloat aspect, mat4 mvp);

#define CHRISTMAS_SNOWFLAKE_COUNT 220u
#define CHRISTMAS_SNOW_FLOATS_PER_VERTEX 6u
#define CHRISTMAS_SNOW_VERTICES_PER_FLAKE 6u

typedef struct
{
	gfloat position[3];
	gfloat color[3];
	gfloat phase;
	gfloat scale;
	gfloat intensity;
} ChristmasLight;

typedef struct
{
	gfloat base_x;
	gfloat base_z;
	gfloat top_y;
	gfloat fall_range;
	gfloat speed;
	gfloat size;
	gfloat phase;
} ChristmasSnowflake;

typedef struct
{
	ChristmasSnowflake *snowflakes;
	guint snowflake_count;
	guint active_snowflakes;
	gfloat *snow_vertices;
	ChristmasLight *lights;
	guint light_count;
	guint active_lights;
	ChristmasSpot spots[CHRISTMAS_HEADS];
	gboolean strobe;
	gdouble sweep;
	gdouble last_time;
	ChristmasRenderQuality quality;
} ChristmasEffects;

void christmas_effects_init(ChristmasEffects *effects,
			    const ChristmasModel *model);
void christmas_effects_free(ChristmasEffects *effects);
void christmas_effects_update(ChristmasEffects *effects,
			      const ChristmasAudioAnalysis *animation);
void christmas_effects_update_quality(ChristmasEffects *effects,
				      const ChristmasAudioAnalysis *animation,
				      ChristmasRenderQuality quality);

#endif
