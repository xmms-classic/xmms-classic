/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_PLACEHOLDER_GL_H
#define CHRISTMAS_TREE_PLACEHOLDER_GL_H

#include "audio_analysis.h"
#include "render_quality.h"

void christmas_placeholder_gl_render(const ChristmasAudioAnalysis *animation,
				     ChristmasRenderQuality quality);
void christmas_placeholder_gl_cleanup(void);

#endif
