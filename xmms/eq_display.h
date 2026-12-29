/*  XMMS - Cross-platform multimedia player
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
#ifndef EQ_DISPLAY_H
#define EQ_DISPLAY_H

#include <glib.h>

#define EQ_DISPLAY_BANDS 10

typedef struct
{
	gboolean playing;
	gboolean available;
	gboolean native;
	gboolean has_frequencies;
	gdouble frequencies[EQ_DISPLAY_BANDS];
}
InputEqInfo;

extern const gdouble eq_display_nominal_hz[EQ_DISPLAY_BANDS];

void eq_display_format_frequency(gdouble hz, gchar * buf, gsize size);
gchar *eq_display_feedback(gint band, gfloat db, const InputEqInfo * info);

#endif
