/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "shaders.h"

#define SCENE_FRAGMENT_BODY \
	"uniform vec4 base_color;\n" \
	"uniform vec3 emissive;\n" \
	"uniform float metal;\n" \
	"uniform vec2 dancer;\n" \
	"uniform vec2 scroll;\n" \
	"uniform sampler2D marquee;\n" \
	"uniform int sprite;\n" \
	"uniform vec4 party;\n" \
	"uniform int surface;\n" \
	"vec3 mirror_ball(vec3 n) {\n" \
	"  vec2 uv = vec2(atan(n.x,n.z)+party.y, asin(clamp(n.y,-1.0,1.0)))*(16.0/3.14159265);\n" \
	"  vec2 tile = (floor(uv)+0.5)*(3.14159265/16.0);\n" \
	"  vec2 edge = abs(fract(uv)-0.5);\n" \
	"  float face = 1.0-smoothstep(0.22,0.5,max(edge.x,edge.y));\n" \
	"  float phase = 4.0*tile.x + 7.0*tile.y - 2.0*party.y;\n" \
	"  float flash = pow(max(0.0,sin(phase)),8.0);\n" \
	"  vec3 hue = mix(vec3(0.11,0.76,1.0),vec3(1.0,0.13,0.65),0.5+0.5*cos(3.0*tile.x-5.0*tile.y));\n" \
	"  vec3 light = hue*(0.52+0.22*n.y+0.18*sin(phase))+flash*(0.48+0.23*party.z+0.35*party.w);\n" \
	"  vec3 reflection = vec3(0.16,0.18,0.36)+0.12*light;\n" \
	"  return mix(reflection,vec3(0.08,0.10,0.21)+light,face);\n" \
	"}\n" \
	"vec3 shaft(vec2 uv) {\n" \
	"  float t = uv.y*0.5+0.5;\n" \
	"  float d = abs(uv.x)/(0.18+0.82*t);\n" \
	"  float haze = 1.0-smoothstep(0.14,1.0,d);\n" \
	"  float core = 1.0-smoothstep(0.32,0.62,d);\n" \
	"  float attenuation = (1.0-0.72*t)*(1.0-smoothstep(0.90,1.0,t));\n" \
	"  return emissive*(0.17*haze+0.18*core)*attenuation;\n" \
	"}\n" \
	"vec3 sign_colour() {\n" \
	"  vec2 p = vec2(local_pos.x+1.54,4.955-local_pos.y)*45.0;\n" \
	"  float x = mod(floor(p.x+scroll.y),scroll.x);\n" \
	"  float y = 16.0+floor(p.y)+32.0*floor(x/2048.0);\n" \
	"  vec2 uv = (vec2(mod(x,2048.0),y)+0.5)/vec2(2048.0,128.0);\n" \
	"  float led = SAMPLE(marquee,uv).a;\n" \
	"  float cell = 1.0-smoothstep(0.31,0.64,length(fract(p)-0.5));\n" \
	"  vec3 tint = mix(vec3(0.14,1.0,0.71),vec3(0.61,1.0,0.34),0.5+0.5*sin(p.x*0.024));\n" \
	"  return vec3(0.004,0.013,0.026)+tint*(0.046*cell+led*(0.66+0.61*cell));\n" \
	"}\n" \
	"vec4 shade_colour(vec3 normal) {\n" \
	"  if (sprite != 0) {\n" \
	"    if (sprite == 3) return vec4(shaft(normal.xy),1.0);\n" \
	"    if (sprite == 5) return vec4(emissive*0.34*exp(-4.5*dot(normal.xy,normal.xy)),1.0);\n" \
	"    vec2 p = abs(normal.xy);\n" \
	"    float r = length(p);\n" \
	"    if (sprite == 4) {\n" \
	"      float d = min(length(normal.xy+vec2(0.33,0.08)),\n" \
	"                    length(normal.xy-vec2(0.32,-0.10)));\n" \
	"      d = min(d, length(normal.xy-vec2(0.02,0.23))-0.10);\n" \
	"      vec3 smoke = base_color.rgb*(0.88+0.22*normal.y);\n" \
	"      return vec4(smoke,base_color.a*(1.0-smoothstep(0.22,0.62,d)));\n" \
	"    }\n" \
	"    if (sprite == 1)\n" \
	"      return vec4(base_color.rgb, 0.82 * (1.0 - smoothstep(0.08, 1.0, r)));\n" \
	"    float glow = max(0.0, exp(-4.8*r) - 0.009);\n" \
	"    float rays = max(0.0, 1.0-r) * exp(-65.0*min(p.x,p.y));\n" \
	"    float core = 1.0 - smoothstep(0.08, 0.16, r);\n" \
	"    return vec4(emissive * (glow + 0.34*rays + core) +\n" \
	"                vec3(0.48*core*base_color.a), 1.0);\n" \
	"  }\n" \
	"  vec3 n = normalize(normal);\n" \
	"  if (surface == 1) return vec4(mirror_ball(n),1.0);\n" \
	"  if (surface == 5) return vec4(sign_colour(),1.0);\n" \
	"  if (surface == 4) {\n" \
	"    float row = max(0.0,(local_pos.y-0.275)*16.66);\n" \
	"    float on = step(floor(row)+0.5,base_color.a*12.0)*step(0.14,fract(row));\n" \
	"    vec3 band = mix(vec3(0.03,0.94,1.0),vec3(0.52,0.17,1.0),smoothstep(2.37,4.58,local_pos.x));\n" \
	"    band = mix(band,vec3(1.0,0.08,0.42),smoothstep(5.0,11.0,row));\n" \
	"    return vec4(vec3(0.012,0.018,0.044)+band*(0.082+on)+on*0.08,1.0);\n" \
	"  }\n" \
	"  float key = max(dot(n, normalize(vec3(-0.43,0.74,0.86))), 0.0);\n" \
	"  float edge = pow(max(0.0,1.0 - abs(n.z)), 2.0);\n" \
	"  float gloss = max(dot(n, normalize(vec3(-0.38,0.45,0.82))), 0.0);\n" \
	"  vec3 lit = base_color.rgb * (vec3(0.22,0.19,0.37) + key*vec3(0.98,0.88,0.74));\n" \
	"  vec3 rim = mix(vec3(0.03,0.64,1.0),vec3(1.0,0.055,0.36),smoothstep(-0.3,0.55,n.x));\n" \
	"  lit += rim*edge*(0.28 + metal*0.26+party.w*0.10);\n" \
	"  lit += base_color.rgb*vec3(0.65,0.10,0.44)*max(0.0,n.x);\n" \
	"  lit += metal * (1.8*pow(gloss,64.0) + 0.32*pow(gloss,8.0));\n" \
	"  if (surface == 2 || surface == 3) {\n" \
	"    vec2 p = surface == 2 ? vec2(local_pos.x+local_pos.z,local_pos.y) : local_pos.xz;\n" \
	"    float grain = sin(p.y*165.0+3.0*sin(p.x*3.0)+cos(p.x*7.0));\n" \
	"    lit = vec3(0.018,0.017,0.05)+base_color.rgb*vec3(0.069,0.089,0.31)*(0.66+0.24*n.y+0.09*grain);\n" \
	"    vec2 q = p*vec2(2.8,4.3)+vec2(party.x*0.6,0.35*sin(party.x));\n" \
	"    float fleck = 1.0-smoothstep(0.025,0.145,length(fract(q)-0.5));\n" \
	"    vec3 tint = mix(vec3(0.04,0.63,1.0),vec3(1.0,0.036,0.38),0.5+0.5*cos(p.x*2.5+party.x));\n" \
	"    float shimmer = max(0.0,sin(dot(floor(q),vec2(5.9,7.7))+party.x));\n" \
	"    lit += tint*(0.037+fleck*shimmer*(0.32+party.z*0.48+party.w*0.23));\n" \
	"    if (surface == 3) {\n" \
	"      vec2 scale = vec2(1.0,1.38);\n" \
	"      float feet = smoothstep(0.12,0.52,min(length((p-vec2(1.82,1.1))*scale),length((p-dancer)*scale)));\n" \
	"      float strips = 0.62+0.38*cos(p.y*88.0+grain);\n" \
	"      float desk = 1.0-smoothstep(0.82,1.35,abs(p.x-3.47));\n" \
	"      lit += strips*desk*vec3(0.07,0.21,0.35)*exp(-max(0.0,p.y-0.6))*(0.35+party.w);\n" \
	"      lit += strips*vec3(0.38,0.05,0.21)*exp(-abs(p.x)*1.8);\n" \
	"      float stage = smoothstep(0.0,0.57,length(max(abs(p-vec2(3.47,0))-vec2(1.3,0.47),0.0)));\n" \
	"      float tree = smoothstep(0.45,1.65,length(p));\n" \
	"      lit *= 0.27+0.73*min(min(feet,stage),tree);\n" \
	"    }\n" \
	"  }\n" \
	"  return vec4(lit + emissive, 1.0);\n" \
	"}\n"

#define SKY_FRAGMENT_BODY \
	"uniform float aspect;\n" \
	"uniform float clock_phase;\n" \
	"float hash21(vec2 p) {\n" \
	"  vec2 q = fract(p * vec2(0.1031, 0.0973));\n" \
	"  q = fract(q * vec2(17.31, 23.97) + q.yx * 5.13);\n" \
	"  return fract((q.x + q.y) * 7.31);\n" \
	"}\n" \
	"float forest(float x, float y) {\n" \
	"  float h = hash21(vec2(floor(x), 1.0));\n" \
	"  float d = abs(fract(x)-0.5);\n" \
	"  return 1.0-smoothstep(0.0,0.003,y - (0.025+0.09*h)*(1.0-2.0*d));\n" \
	"}\n" \
	"vec3 sky_colour(vec2 uv) {\n" \
	"  float x = (uv.x-0.5)*aspect;\n" \
	"  float y = (uv.y-0.3)*1.6;\n" \
	"  vec3 colour = mix(vec3(0.11,0.13,0.34), vec3(0.008,0.01,0.045),\n" \
	"                    smoothstep(0.19, 0.94, y));\n" \
	"  float u = x + 0.12*y + 0.035*sin(clock_phase);\n" \
	"  float arc = 0.56 + 0.10*sin(6.0*u+clock_phase) + 0.045*cos(13.0*u);\n" \
	"  float veil = smoothstep(arc-0.1, arc, y) * exp(-6.0*max(y-arc,0.0));\n" \
	"  colour += vec3(0.01,0.22,0.26)*veil*(0.7+0.17*sin(43.0*u)+0.08*cos(97.0*u));\n" \
	"  vec2 p = vec2(x,y)*26.0;\n" \
	"  float h = hash21(floor(p));\n" \
	"  vec2 centre = 0.18+0.64*vec2(h,hash21(floor(p)+5.7));\n" \
	"  float star = 1.0 - smoothstep(0.0, 0.085, length(fract(p)-centre));\n" \
	"  colour += star * step(0.69,h) * (0.58+0.35*sin(clock_phase*9.0+h*90.0));\n" \
	"  float ridge = 0.235+0.064*sin(9.0*x)+0.043*cos(19.0*x)+0.012*sin(66.0*x);\n" \
	"  colour = mix(colour,vec3(0.105,0.19,0.35),forest(x*44.0,y-ridge));\n" \
	"  float hill = 0.16+0.045*cos(7.0*x+1.5);\n" \
	"  colour = mix(colour,vec3(0.038,0.085,0.19),forest(x*26.0,y-hill));\n" \
	"  colour = mix(colour,vec3(0.023,0.045,0.115),1.0-smoothstep(0.0,0.2,y));\n" \
	"  return colour * (1.0-0.44*smoothstep(0.3,0.92, length(vec2(x,y-0.5))));\n" \
	"}\n"

#define SCENE_VERTEX_BODY \
	"uniform mat3 rotation;\n" \
	"uniform int sprite;\n" \
	"void main() {\n" \
	"  vec3 pos = position;\n" \
	"  if (sprite == 3) pos.x *= 0.59 + 0.41*position.y;\n" \
	"  gl_Position = mvp * vec4(pos, 1.0);\n" \
	"  local_pos = position;\n" \
	"  vertex_normal = sprite == 0 ? rotation*normal : pos;\n" \
	"  if (sprite == 1) vertex_normal = normal;\n" \
	"}\n"

ShaderPair christmas_scene_shader_sources(void)
{
	static const gchar *gles_vertex =
		"#version 100\n"
		"precision highp float;\n"
		"uniform mat4 mvp;\n"
		"attribute vec3 position;\n"
		"attribute vec3 normal;\n"
		"varying highp vec3 local_pos;\n"
		"varying mediump vec3 vertex_normal;\n"
		SCENE_VERTEX_BODY;
	static const gchar *gles_fragment =
		"#version 100\n"
		"precision highp float;\n"
		"precision highp int;\n"
		"#define SAMPLE texture2D\n"
		"varying highp vec3 local_pos;\n"
		"varying mediump vec3 vertex_normal;\n" SCENE_FRAGMENT_BODY
		"void main() {\n"
		"  gl_FragColor = shade_colour(vertex_normal);\n"
		"}\n";
	static const gchar *legacy_vertex =
		"#version 120\n"
		"uniform mat4 mvp;\n"
		"attribute vec3 position;\n"
		"attribute vec3 normal;\n"
		"varying vec3 local_pos;\n"
		"varying vec3 vertex_normal;\n"
		SCENE_VERTEX_BODY;
	static const gchar *legacy_fragment =
		"#version 120\n"
		"#define SAMPLE texture2D\n"
		"varying vec3 local_pos;\n"
		"varying vec3 vertex_normal;\n" SCENE_FRAGMENT_BODY
		"void main() {\n"
		"  gl_FragColor = shade_colour(vertex_normal);\n"
		"}\n";
	static const gchar *core_vertex =
		"#version 150\n"
		"uniform mat4 mvp;\n"
		"in vec3 position;\n"
		"in vec3 normal;\n"
		"out vec3 local_pos;\n"
		"out vec3 vertex_normal;\n"
		SCENE_VERTEX_BODY;
	static const gchar *core_fragment =
		"#version 150\n"
		"#define SAMPLE texture\n"
		"in vec3 local_pos;\n"
		"in vec3 vertex_normal;\n"
		"out vec4 fragment_colour;\n" SCENE_FRAGMENT_BODY
		"void main() {\n"
		"  fragment_colour = shade_colour(vertex_normal);\n"
		"}\n";

	return vis_plugin_gl_select_shader(
		&(ShaderPair) { gles_vertex, gles_fragment },
		&(ShaderPair) { legacy_vertex, legacy_fragment },
		&(ShaderPair) { core_vertex, core_fragment });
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

	return vis_plugin_gl_select_shader(
		&(ShaderPair) { gles_vertex, gles_fragment },
		&(ShaderPair) { legacy_vertex, legacy_fragment },
		&(ShaderPair) { core_vertex, core_fragment });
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

	return vis_plugin_gl_select_shader(
		&(ShaderPair) { gles_vertex, gles_fragment },
		&(ShaderPair) { legacy_vertex, legacy_fragment },
		&(ShaderPair) { core_vertex, core_fragment });
}
