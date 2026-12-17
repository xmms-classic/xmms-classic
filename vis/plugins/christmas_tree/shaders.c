/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "shaders.h"

#include <epoxy/gl.h>
#include <stdio.h>

#define SCENE_FRAGMENT_BODY \
	"uniform vec4 base_color;\n" \
	"uniform vec3 emissive;\n" \
	"vec3 shade_colour(vec3 normal) {\n" \
	"  vec3 n = normalize(normal);\n" \
	"  vec3 key_dir = normalize(vec3(-0.35, 0.75, 0.55));\n" \
	"  vec3 fill_dir = normalize(vec3(0.6, 0.25, 0.4));\n" \
	"  float key = max(dot(n, key_dir), 0.0);\n" \
	"  float fill = max(dot(n, fill_dir), 0.0);\n" \
	"  vec3 base = clamp(base_color.rgb, 0.0, 1.0);\n" \
	"  vec3 lit = base * (0.28 + 0.85 * key + 0.22 * fill);\n" \
	"  lit += base * vec3(0.05, 0.07, 0.14);\n" \
	"  lit += emissive;\n" \
	"  return clamp(lit, 0.0, 1.0);\n" \
	"}\n"

#define SKY_FRAGMENT_BODY \
	"uniform float aspect;\n" \
	"float hash21(vec2 p) {\n" \
	"  vec2 q = fract(p * vec2(0.1031, 0.0973));\n" \
	"  q = fract(q * vec2(17.31, 23.97) + q.yx * 5.13);\n" \
	"  q = fract(q * vec2(31.17, 19.73) + q.yx);\n" \
	"  return fract((q.x + q.y) * 7.31);\n" \
	"}\n" \
	"vec3 sky_colour(vec2 uv) {\n" \
	"  float y = clamp(uv.y, 0.0, 1.0);\n" \
	"  vec3 bottom = vec3(0.015, 0.035, 0.10);\n" \
	"  vec3 horizon = vec3(0.035, 0.075, 0.20);\n" \
	"  vec3 top = vec3(0.010, 0.020, 0.085);\n" \
	"  vec3 colour = mix(bottom, horizon, smoothstep(0.0, 0.42, y));\n" \
	"  colour = mix(colour, top, smoothstep(0.42, 1.0, y));\n" \
	"  vec2 p = vec2(uv.x * aspect, uv.y) * 22.0;\n" \
	"  vec2 cell = floor(p);\n" \
	"  vec2 local = fract(p);\n" \
	"  float h = hash21(cell);\n" \
	"  float h2 = hash21(cell + vec2(17.0, 31.0));\n" \
	"  vec2 centre = vec2(0.25 + 0.5 * h2, 0.25 + 0.5 * hash21(cell + 5.7));\n" \
	"  float star = 1.0 - smoothstep(0.0, 0.11, length(local - centre));\n" \
	"  float star_mask = step(0.76, h) * smoothstep(0.18, 0.45, y);\n" \
	"  colour += vec3(0.95, 0.97, 1.0) * star * star_mask * (0.65 + 0.35 * h2);\n" \
	"  return colour;\n" \
	"}\n"


gboolean christmas_shader_context_is_gles(void)
{
	const gchar *version = (const gchar *) glGetString(GL_VERSION);

	return version && g_str_has_prefix(version, "OpenGL ES");
}

static gboolean context_needs_core_glsl(void)
{
	const gchar *version = (const gchar *) glGetString(GL_VERSION);
	gint major = 0;
	gint minor = 0;

	if (!version || !g_ascii_isdigit(version[0]))
		return FALSE;
	if (sscanf(version, "%d.%d", &major, &minor) != 2)
		return FALSE;
	return major > 3 || (major == 3 && minor >= 2);
}

ShaderPair christmas_scene_shader_sources(void)
{
	static const gchar *gles_vertex =
		"#version 100\n"
		"precision mediump float;\n"
		"uniform mat4 mvp;\n"
		"attribute vec3 position;\n"
		"attribute vec3 normal;\n"
		"varying vec3 vertex_normal;\n"
		"void main() {\n"
		"  gl_Position = mvp * vec4(position, 1.0);\n"
		"  vertex_normal = normal;\n"
		"}\n";
	static const gchar *gles_fragment =
		"#version 100\n"
		"precision mediump float;\n"
		"varying vec3 vertex_normal;\n" SCENE_FRAGMENT_BODY
		"void main() {\n"
		"  gl_FragColor = vec4(shade_colour(vertex_normal), "
		"base_color.a);\n"
		"}\n";
	static const gchar *legacy_vertex =
		"#version 120\n"
		"uniform mat4 mvp;\n"
		"attribute vec3 position;\n"
		"attribute vec3 normal;\n"
		"varying vec3 vertex_normal;\n"
		"void main() {\n"
		"  gl_Position = mvp * vec4(position, 1.0);\n"
		"  vertex_normal = normal;\n"
		"}\n";
	static const gchar *legacy_fragment =
		"#version 120\n"
		"varying vec3 vertex_normal;\n" SCENE_FRAGMENT_BODY
		"void main() {\n"
		"  gl_FragColor = vec4(shade_colour(vertex_normal), "
		"base_color.a);\n"
		"}\n";
	static const gchar *core_vertex =
		"#version 150\n"
		"uniform mat4 mvp;\n"
		"in vec3 position;\n"
		"in vec3 normal;\n"
		"out vec3 vertex_normal;\n"
		"void main() {\n"
		"  gl_Position = mvp * vec4(position, 1.0);\n"
		"  vertex_normal = normal;\n"
		"}\n";
	static const gchar *core_fragment =
		"#version 150\n"
		"in vec3 vertex_normal;\n"
		"out vec4 fragment_colour;\n" SCENE_FRAGMENT_BODY
		"void main() {\n"
		"  fragment_colour = vec4(shade_colour(vertex_normal), "
		"base_color.a);\n"
		"}\n";

	if (!christmas_shader_context_is_gles())
	{
		if (context_needs_core_glsl())
			return (ShaderPair) { core_vertex, core_fragment };
		return (ShaderPair) { legacy_vertex, legacy_fragment };
	}
	return (ShaderPair) { gles_vertex, gles_fragment };
}

ShaderPair christmas_sky_shader_sources(void)
{
	static const gchar *gles_vertex =
		"#version 100\n"
		"attribute vec2 position;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_Position = vec4(position, 0.0, 1.0);\n"
		"  uv = position * 0.5 + 0.5;\n"
		"}\n";
	static const gchar *gles_fragment =
		"#version 100\n"
		"precision mediump float;\n"
		"varying vec2 uv;\n" SKY_FRAGMENT_BODY
		"void main() {\n"
		"  gl_FragColor = vec4(sky_colour(uv), 1.0);\n"
		"}\n";
	static const gchar *legacy_vertex =
		"#version 120\n"
		"attribute vec2 position;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_Position = vec4(position, 0.0, 1.0);\n"
		"  uv = position * 0.5 + 0.5;\n"
		"}\n";
	static const gchar *legacy_fragment =
		"#version 120\n"
		"varying vec2 uv;\n" SKY_FRAGMENT_BODY
		"void main() {\n"
		"  gl_FragColor = vec4(sky_colour(uv), 1.0);\n"
		"}\n";
	static const gchar *core_vertex =
		"#version 150\n"
		"in vec2 position;\n"
		"out vec2 uv;\n"
		"void main() {\n"
		"  gl_Position = vec4(position, 0.0, 1.0);\n"
		"  uv = position * 0.5 + 0.5;\n"
		"}\n";
	static const gchar *core_fragment =
		"#version 150\n"
		"in vec2 uv;\n"
		"out vec4 fragment_colour;\n" SKY_FRAGMENT_BODY
		"void main() {\n"
		"  fragment_colour = vec4(sky_colour(uv), 1.0);\n"
		"}\n";

	if (!christmas_shader_context_is_gles())
	{
		if (context_needs_core_glsl())
			return (ShaderPair) { core_vertex, core_fragment };
		return (ShaderPair) { legacy_vertex, legacy_fragment };
	}
	return (ShaderPair) { gles_vertex, gles_fragment };
}

ShaderPair christmas_placeholder_shader_sources(void)
{
	static const gchar *gles_vertex =
		"#version 100\n"
		"precision mediump float;\n"
		"attribute vec2 position;\n"
		"attribute vec2 texcoord;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_Position = vec4(position, 0.0, 1.0);\n"
		"  uv = texcoord;\n"
		"}\n";
	static const gchar *gles_fragment =
		"#version 100\n"
		"precision mediump float;\n"
		"uniform sampler2D image;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_FragColor = texture2D(image, uv);\n"
		"}\n";
	static const gchar *legacy_vertex =
		"#version 120\n"
		"attribute vec2 position;\n"
		"attribute vec2 texcoord;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_Position = vec4(position, 0.0, 1.0);\n"
		"  uv = texcoord;\n"
		"}\n";
	static const gchar *legacy_fragment =
		"#version 120\n"
		"uniform sampler2D image;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_FragColor = texture2D(image, uv);\n"
		"}\n";
	static const gchar *core_vertex =
		"#version 150\n"
		"in vec2 position;\n"
		"in vec2 texcoord;\n"
		"out vec2 uv;\n"
		"void main() {\n"
		"  gl_Position = vec4(position, 0.0, 1.0);\n"
		"  uv = texcoord;\n"
		"}\n";
	static const gchar *core_fragment =
		"#version 150\n"
		"uniform sampler2D image;\n"
		"in vec2 uv;\n"
		"out vec4 fragment_colour;\n"
		"void main() {\n"
		"  fragment_colour = texture(image, uv);\n"
		"}\n";

	if (!christmas_shader_context_is_gles())
	{
		if (context_needs_core_glsl())
			return (ShaderPair) { core_vertex, core_fragment };
		return (ShaderPair) { legacy_vertex, legacy_fragment };
	}
	return (ShaderPair) { gles_vertex, gles_fragment };
}
