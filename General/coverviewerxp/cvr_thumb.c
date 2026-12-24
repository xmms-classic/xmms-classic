/* CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "cvr_thumb.h"
#include "cvr_dirty.h"

#include "xmms/skin.h"

gboolean cvr_thumb_visible(const CvrLayout *l, gboolean skinned)
{
	return skinned && l->lyrics_w > 0 && l->index_h == 0;
}

gint cvr_thumb_y(const CvrState *st, const CvrLayout *l, gint visible)
{
	gint n = st->lrc && st->lrc->lines ? (gint) st->lrc->lines->len : 0;
	gint scroll, max_y, y;

	if (n <= 0 || visible < 1 || n <= visible)
		return l->body_y;
	scroll = st->lyrics_scroll;
	if (scroll < 0)
		scroll = 0;
	if (scroll > n - 1)
		scroll = n - 1;
	max_y = l->body_y + l->body_h - CVR_THUMB_H;
	y = l->body_y + (scroll * l->body_h) / (n - visible + 1);
	if (y > max_y || scroll >= n - visible)
		y = max_y;
	return y;
}

void cvr_thumb_paint(CvrState *st, cairo_t *cr, const CvrLayout *l,
		     gint width, gint visible, gboolean skinned)
{
	gint y;

	if (!cvr_thumb_visible(l, skinned))
		return;
	y = cvr_thumb_y(st, l, visible);
	if (!cvr_clip_intersects(cr, width - 15, y, CVR_THUMB_W, CVR_THUMB_H))
		return;
	skin_draw_pixmap(cr, SKIN_PLEDIT, 52, 53, width - 15, y,
			 CVR_THUMB_W, CVR_THUMB_H);
}
