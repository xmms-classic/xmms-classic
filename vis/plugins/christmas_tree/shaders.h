/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_SHADERS_H
#define CHRISTMAS_TREE_SHADERS_H

#include <glib.h>

#include "vis_plugin_gl.h"

typedef VisShaderPair ShaderPair;

ShaderPair christmas_scene_shader_sources(void);
ShaderPair christmas_sky_shader_sources(void);
ShaderPair christmas_placeholder_shader_sources(void);

#endif
