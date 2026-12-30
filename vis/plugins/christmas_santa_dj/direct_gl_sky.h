/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_DIRECT_GL_SKY_H
#define CHRISTMAS_TREE_DIRECT_GL_SKY_H

#include <glib.h>

gboolean christmas_direct_gl_sky_init(gboolean use_vao);
void christmas_direct_gl_sky_draw(gfloat aspect, gfloat time);
void christmas_direct_gl_sky_cleanup(void);

#endif
