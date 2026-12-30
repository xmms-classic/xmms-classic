/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_DIRECT_GL_H
#define CHRISTMAS_TREE_DIRECT_GL_H

#include "audio_analysis.h"
#include "gltf_loader.h"
#include "render_quality.h"

void christmas_direct_gl_title(const gchar *title);
void christmas_direct_gl_render(const ChristmasModel *model,
				const ChristmasAudioAnalysis *animation,
				ChristmasRenderQuality quality);
void christmas_direct_gl_cleanup(void);

#endif
