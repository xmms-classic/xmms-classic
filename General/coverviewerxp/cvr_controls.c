/*
 * CoverViewerXP plugin for XMMS Classic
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
#include "cvr_controls.h"

#include "xmms/skin.h"

static gboolean rect_has(const GdkRectangle *r, gdouble x, gdouble y)
{
	return x >= r->x && x < r->x + r->width &&
	       y >= r->y && y < r->y + r->height;
}

void cvr_controls_compute(gboolean skinned, gint width, gint height,
			  CvrLayout *l)
{
	l->controls = skinned && l->buttons_h > 0;
	if (!l->controls)
		return;
	l->transport = (GdkRectangle){ 11, height - 31, 114, 18 };
	l->eject = (GdkRectangle){ 130, height - 31, 22, 16 };
	l->shuffle = (GdkRectangle){ width - 93, height - 31, 46, 15 };
	l->repeat = (GdkRectangle){ width - 47, height - 31, 28, 15 };
}

void cvr_controls_paint(CvrState *st, cairo_t *cr, gint width, gint height,
			const CvrLayout *l)
{
	if (!l->controls)
		return;
	skin_draw_pixmap(cr, SKIN_CBUTTONS, 0, 0, 11, height - 31, 114, 18);
	if (l->index_h)
		return;
	skin_draw_pixmap(cr, SKIN_MAIN, 164, 88, width - 93, height - 30,
			 74, 19);
	skin_draw_pixmap(cr, SKIN_CBUTTONS, 114, 0, 130, height - 31, 22, 16);
	skin_draw_pixmap(cr, SKIN_SHUFREP, 28, st->shuffle ? 30 : 0,
			 width - 93, height - 31, 46, 15);
	skin_draw_pixmap(cr, SKIN_SHUFREP, 0, st->repeat ? 30 : 0,
			 width - 47, height - 31, 28, 15);
}

gboolean cvr_controls_hit(const CvrLayout *l, gdouble x, gdouble y,
			  CvrHit *hit)
{
	static const gint xs[5] = { 0, 23, 46, 69, 92 };
	static const CvrHitKind zones[3] = { CVR_HIT_EJECT, CVR_HIT_SHUFFLE,
					     CVR_HIT_REPEAT };
	const GdkRectangle *rects[3];
	gint i;

	if (!l->controls)
		return FALSE;
	if (rect_has(&l->transport, x, y))
	{
		for (i = 4; i >= 0; i--)
		{
			if (x >= l->transport.x + xs[i])
			{
				hit->kind = (CvrHitKind) (CVR_HIT_PREV + i);
				return TRUE;
			}
		}
	}
	rects[0] = &l->eject;
	rects[1] = &l->shuffle;
	rects[2] = &l->repeat;
	if (!l->index_h)
	{
		for (i = 0; i < 3; i++)
		{
			if (rect_has(rects[i], x, y))
			{
				hit->kind = zones[i];
				return TRUE;
			}
		}
	}
	return FALSE;
}
