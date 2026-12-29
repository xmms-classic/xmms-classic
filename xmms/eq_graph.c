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

#include "eq_gain.h"

gint eq_graph_preamp_y(gfloat preamp)
{
	gint y;

	if (!isfinite(preamp))
		preamp = 0.0f;
	y = 9 - (gint) round(((gdouble) preamp / EQ_GAIN_DB_MAX) * 9.0);
	return CLAMP(y, 0, 18);
}

gint eq_graph_band_y(gfloat db)
{
	gint y;

	if (!isfinite(db))
		db = 0.0f;
	y = 9 - (gint) round(((gdouble) db / EQ_GAIN_DB_MAX) * 9.0);
	return CLAMP(y, 0, 18);
}

void init_spline(gfloat * x, gfloat * y, gint n, gfloat * y2)
{
	gint i, k;
	gfloat p, qn, sig, un, *u;

	u = (gfloat *) g_malloc(n * sizeof (gfloat));

	y2[0] = u[0] = 0.0;

	for (i = 1; i < n - 1; i++)
	{
		sig = ((gfloat) x[i] - x[i - 1]) / ((gfloat) x[i + 1] - x[i - 1]);
		p = sig * y2[i - 1] + 2.0;
		y2[i] = (sig - 1.0) / p;
		u[i] = (((gfloat) y[i + 1] - y[i]) / (x[i + 1] - x[i])) - (((gfloat) y[i] - y[i - 1]) / (x[i] - x[i - 1]));
		u[i] = (6.0 * u[i] / (x[i + 1] - x[i - 1]) - sig * u[i - 1]) / p;
	}
	qn = un = 0.0;

	y2[n - 1] = (un - qn * u[n - 2]) / (qn * y2[n - 2] + 1.0);
	for (k = n - 2; k >= 0; k--)
		y2[k] = y2[k] * y2[k + 1] + u[k];
	g_free(u);
}

float eval_spline(gfloat xa[], gfloat ya[], gfloat y2a[], gint n, gfloat x)
{
	gint klo, khi, k;
	gfloat h, b, a;

	klo = 0;
	khi = n - 1;
	while (khi - klo > 1)
	{
		k = (khi + klo) >> 1;
		if (xa[k] > x)
			khi = k;
		else
			klo = k;
	}
	h = xa[khi] - xa[klo];
	a = (xa[khi] - x) / h;
	b = (x - xa[klo]) / h;
	return (a * ya[klo] + b * ya[khi] + ((a * a * a - a) * y2a[klo] + (b * b * b - b) * y2a[khi]) * (h * h) / 6.0);
}

void eqgraph_draw(Widget * w)
{
	EqGraph *eg = (EqGraph *) w;
	cairo_t *cr;
	guint32 cols[19];
	gint i, y, ymin, ymax, py = 0;
	gfloat x[] = {0, 11, 23, 35, 47, 59, 71, 83, 97, 109}, yf[10];

	void (*__init_spline)(gfloat *, gfloat *, gint, gfloat *) =
	    init_spline;

	cr = cairo_create(eg->eg_widget.parent);
	cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);

	skin_draw_pixmap(cr, SKIN_EQMAIN,
			 0, 294, eg->eg_widget.x, eg->eg_widget.y,
			 eg->eg_widget.width, eg->eg_widget.height);
	skin_draw_pixmap(cr, SKIN_EQMAIN,
			 0, 314, eg->eg_widget.x,
			 eg->eg_widget.y + eq_graph_preamp_y(cfg.equalizer_preamp),
			 eg->eg_widget.width, 1);

	skin_get_eq_spline_colors(&cols);

	__init_spline(x, cfg.equalizer_bands, 10, yf);
	for (i = 0; i < 109; i++)
	{
		y = eq_graph_band_y(eval_spline(x, cfg.equalizer_bands, yf, 10, i));
		if (!i)
			py = y;
		if (y < py)
		{
			ymin = y;
			ymax = py;
		}
		else
		{
			ymin = py;
			ymax = y;
		}
		py = y;
		for (y = ymin; y <= ymax; y++)
		{
			guint32 col = cols[y];

			cairo_set_source_rgb(cr, ((col >> 16) & 0xff) / 255.0,
					     ((col >> 8) & 0xff) / 255.0,
					     (col & 0xff) / 255.0);
			cairo_rectangle(cr, eg->eg_widget.x + i + 2,
					eg->eg_widget.y + y, 1, 1);
			cairo_fill(cr);
		}
	}
	cairo_destroy(cr);
}

EqGraph *create_eqgraph(GList ** wlist, cairo_surface_t * parent, gint x, gint y)
{
	EqGraph *eg;

	eg = (EqGraph *) g_malloc0(sizeof (EqGraph));
	eg->eg_widget.parent = parent;
	eg->eg_widget.x = x;
	eg->eg_widget.y = y;
	eg->eg_widget.width = 113;
	eg->eg_widget.height = 19;
	eg->eg_widget.visible = TRUE;
	eg->eg_widget.draw = eqgraph_draw;
	add_widget(wlist, eg);
	return eg;
}
