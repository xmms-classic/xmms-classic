/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "xmms.h"

#include "eq_display.h"
#include "eq_state.h"

static guint eqslider_info_timeout;

static void eqslider_set_mainwin_text_transient(EqSlider * es);

static gboolean eqslider_info_timeout_cb(gpointer data)
{
	(void) data;

	eqslider_info_timeout = 0;
	mainwin_release_info_text();
	return G_SOURCE_REMOVE;
}

static void eqslider_cancel_info_timeout(void)
{
	if (eqslider_info_timeout)
	{
		g_source_remove(eqslider_info_timeout);
		eqslider_info_timeout = 0;
	}
}

static void eqslider_commit_value(EqSlider * es, gfloat value)
{
	gfloat clamped;

	if (!eq_gain_clamp_db(value, &clamped))
		return;
	es->es_value = clamped;
	es->es_position = eq_value_to_position(clamped);
	if (es->es_band == EQ_STATE_PREAMP)
		equalizerwin_set_preamp(clamped);
	else
		equalizerwin_set_band(es->es_band, clamped);
}

static void eqslider_commit_position(EqSlider * es, gint position)
{
	position = eq_position_clamp(position);
	eqslider_commit_value(es, eq_position_to_value(position));
}

void eqslider_set_position(EqSlider * es, gfloat pos)
{
	gfloat clamped;

	if (!eq_gain_clamp_db(pos, &clamped))
		clamped = 0.0f;
	es->es_value = clamped;
	es->es_position = eq_value_to_position(clamped);
	draw_widget(es);
}

void eqslider_scroll(EqSlider * es, gint dir)
{
	eqslider_commit_value(es, es->es_value -
			      (gfloat) (dir * EQ_SLIDER_STEP_DB));
	draw_widget(es);
	eqslider_set_mainwin_text_transient(es);
}

void eqslider_nudge(EqSlider * es, gfloat delta)
{
	eqslider_commit_value(es, es->es_value + delta);
	draw_widget(es);
	eqslider_set_mainwin_text_transient(es);
}

gfloat eqslider_get_position(EqSlider * es)
{
	return es->es_value;
}

void eqslider_draw(Widget * w)
{
	EqSlider *es = (EqSlider *) w;
	cairo_t *cr;
	SkinIndex src;
	gint frame;

	src = SKIN_EQMAIN;
	cr = cairo_create(es->es_widget.parent);

	frame = 27 - ((es->es_position * 27) / 50);
	if (frame < 14)
		skin_draw_pixmap(cr, src, (frame * 15) + 13, 164, es->es_widget.x, es->es_widget.y, es->es_widget.width, es->es_widget.height);
	else
		skin_draw_pixmap(cr, src, ((frame - 14) * 15) + 13, 229, es->es_widget.x, es->es_widget.y, es->es_widget.width, es->es_widget.height);
	if (es->es_isdragging)
		skin_draw_pixmap(cr, src, 0, 176, es->es_widget.x + 1, es->es_widget.y + es->es_position, 11, 11);
	else
		skin_draw_pixmap(cr, src, 0, 164, es->es_widget.x + 1, es->es_widget.y + es->es_position, 11, 11);
	cairo_destroy(cr);
}

static void eqslider_report_info(EqSlider * es, gboolean transient)
{
	InputEqInfo info;
	gchar *tmp;

	input_get_eq_info(&info);
	tmp = eq_display_feedback(es->es_band, es->es_value, &info);
	eqslider_cancel_info_timeout();
	mainwin_lock_info_text(tmp);
	g_free(tmp);
	if (transient)
		eqslider_info_timeout = g_timeout_add(
			1000, eqslider_info_timeout_cb, NULL);
}

void eqslider_set_mainwin_text(EqSlider * es)
{
	eqslider_report_info(es, FALSE);
}

static void eqslider_set_mainwin_text_transient(EqSlider * es)
{
	eqslider_report_info(es, TRUE);
}

void eqslider_button_press_cb(GtkWidget * w, WidgetEvent * event, gpointer data)
{
	EqSlider *es = (EqSlider *) data;
	gint y;

	if (inside_widget(event->x, event->y, &es->es_widget))
	{
		if (event->button == 1)
		{
			y = event->y - es->es_widget.y;
			eqslider_cancel_info_timeout();
			es->es_isdragging = TRUE;
			if (y >= es->es_position && y < es->es_position + 11)
				es->es_drag_y = y - es->es_position;
			else
			{
				es->es_drag_y = 5;
				eqslider_commit_position(es, y - 5);
			}
			eqslider_report_info(es, FALSE);
			draw_widget(es);
		}
		if (event->button == 4)
			eqslider_scroll(es, -1);
		if (event->button == 5)
			eqslider_scroll(es, 1);
	}
}

void eqslider_motion_cb(GtkWidget * w, WidgetEvent * event, gpointer data)
{
	EqSlider *es = (EqSlider *) data;
	gint y;

	y = event->y - es->es_widget.y;
	if (es->es_isdragging)
	{
		eqslider_commit_position(es, y - es->es_drag_y);
		eqslider_report_info(es, FALSE);
		draw_widget(es);
	}
}

void eqslider_button_release_cb(GtkWidget * w, WidgetEvent * event, gpointer data)
{
	EqSlider *es = (EqSlider *) data;

	if (es->es_isdragging)
	{
		es->es_isdragging = FALSE;
		eqslider_cancel_info_timeout();
		mainwin_release_info_text();
		draw_widget(es);
	}
}

EqSlider *create_eqslider(GList ** wlist, cairo_surface_t * parent, gint x,
			  gint y, gint band)
{
	EqSlider *es;

	es = (EqSlider *) g_malloc0(sizeof (EqSlider));
	es->es_widget.parent = parent;
	es->es_widget.x = x;
	es->es_widget.y = y;
	es->es_band = band;
	es->es_widget.width = 14;
	es->es_widget.height = 63;
	es->es_widget.visible = TRUE;
	es->es_widget.button_press_cb = eqslider_button_press_cb;
	es->es_widget.button_release_cb = eqslider_button_release_cb;
	es->es_widget.motion_cb = eqslider_motion_cb;
	es->es_widget.draw = eqslider_draw;
	add_widget(wlist, es);
	return es;
}
