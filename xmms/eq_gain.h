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
#ifndef EQ_GAIN_H
#define EQ_GAIN_H

#include <glib.h>

#define EQ_GAIN_DB_MIN (-12.0)
#define EQ_GAIN_DB_MAX (12.0)
#define EQ_GAIN_DB_PER_LEGACY 0.6020599913279624

double eq_gain_legacy_to_db_unclamped(double legacy);
gboolean eq_gain_clamp_db(double db, gfloat *out);
gboolean eq_gain_legacy_to_db(double legacy, gfloat *out);
gboolean eq_gain_db_to_legacy(double db, gfloat *out);

#endif
