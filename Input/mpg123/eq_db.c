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
#include "mpg123.h"
#include "xmms/input_eq_db.h"

static gboolean mpg123_eq_db_set(int on, gfloat preamp_db,
				 const gfloat *bands_db)
{
	return mpg123_set_eq_db(on, preamp_db, bands_db);
}

static gboolean mpg123_eq_db_get_band_hz(double *out)
{
	if (!out)
		return FALSE;
	mpg123_eq_get_band_hz(out);
	return TRUE;
}

static const XmmsInputEqDbV1 mpg123_eq_db = {
	.magic = XMMS_INPUT_EQ_DB_V1_MAGIC,
	.version = XMMS_INPUT_EQ_DB_V1_VERSION,
	.struct_size = sizeof (XmmsInputEqDbV1),
	.plugin = &mpg123_ip,
	.set_eq_db = mpg123_eq_db_set,
	.get_band_hz = mpg123_eq_db_get_band_hz,
	.band_count = XMMS_INPUT_EQ_DB_BANDS,
};

const XmmsInputEqDbV1 *get_iplugin_eq_db_v1(InputPlugin *plugin)
{
	return plugin == &mpg123_ip ? &mpg123_eq_db : NULL;
}
