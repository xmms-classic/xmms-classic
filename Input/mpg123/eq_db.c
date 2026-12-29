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
#include "xmms/eq_gain.h"
#include "xmms/input_eq_db.h"

static const double mpg123_eq_band_hz[XMMS_INPUT_EQ_DB_BANDS] = {
	31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
};

static gboolean mpg123_set_eq_db(int on, gfloat preamp_db,
				 const gfloat *bands_db)
{
	gfloat preamp, bands[XMMS_INPUT_EQ_DB_BANDS];
	int i;

	if (!eq_gain_db_to_legacy(preamp_db, &preamp))
		return FALSE;
	for (i = 0; i < XMMS_INPUT_EQ_DB_BANDS; i++)
		if (!eq_gain_db_to_legacy(bands_db[i], &bands[i]))
			return FALSE;
	mpg123_set_eq(on, preamp, bands);
	return TRUE;
}

static const XmmsInputEqDbV1 mpg123_eq_db = {
	.magic = XMMS_INPUT_EQ_DB_V1_MAGIC,
	.version = XMMS_INPUT_EQ_DB_V1_VERSION,
	.struct_size = sizeof (XmmsInputEqDbV1),
	.plugin = &mpg123_ip,
	.set_eq_db = mpg123_set_eq_db,
	.band_hz = mpg123_eq_band_hz,
	.band_count = XMMS_INPUT_EQ_DB_BANDS,
};

const XmmsInputEqDbV1 *get_iplugin_eq_db_v1(InputPlugin *plugin)
{
	return plugin == &mpg123_ip ? &mpg123_eq_db : NULL;
}
