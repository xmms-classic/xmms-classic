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
#include <math.h>

#include "eq_gain.h"

double eq_gain_legacy_to_db_unclamped(double legacy)
{
	return legacy * EQ_GAIN_DB_PER_LEGACY;
}

gboolean eq_gain_clamp_db(double db, gfloat *out)
{
	if (!isfinite(db))
		return FALSE;
	if (db < EQ_GAIN_DB_MIN)
		db = EQ_GAIN_DB_MIN;
	else if (db > EQ_GAIN_DB_MAX)
		db = EQ_GAIN_DB_MAX;
	if (out)
		*out = (gfloat) db;
	return TRUE;
}

gboolean eq_gain_legacy_to_db(double legacy, gfloat *out)
{
	if (!isfinite(legacy))
		return FALSE;
	return eq_gain_clamp_db(eq_gain_legacy_to_db_unclamped(legacy),
				out);
}

gboolean eq_gain_db_to_legacy(double db, gfloat *out)
{
	gfloat clamped;

	if (!eq_gain_clamp_db(db, &clamped))
		return FALSE;
	if (out)
		*out = (gfloat) ((double) clamped / EQ_GAIN_DB_PER_LEGACY);
	return TRUE;
}
