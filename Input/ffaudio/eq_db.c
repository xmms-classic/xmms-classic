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
#include "equalizer.h"
#include "xmms/eq_gain.h"
#include "xmms/input_eq_db.h"

InputPlugin *ffaudio_eq_db_plugin(void);

static gboolean ffaudio_set_eq_db(int on, gfloat preamp_db,
				  const gfloat *bands_db)
{
	InputPlugin *plugin = ffaudio_eq_db_plugin();
	gfloat preamp, bands[FFAUDIO_EQ_BANDS];
	int i;

	if (!plugin || !plugin->set_eq)
		return FALSE;
	if (!eq_gain_db_to_legacy(preamp_db, &preamp))
		return FALSE;
	for (i = 0; i < FFAUDIO_EQ_BANDS; i++)
		if (!eq_gain_db_to_legacy(bands_db[i], &bands[i]))
			return FALSE;
	plugin->set_eq(on, preamp, bands);
	return TRUE;
}

static XmmsInputEqDbV1 ffaudio_eq_db;
static gsize ffaudio_eq_db_once;

const XmmsInputEqDbV1 *get_iplugin_eq_db_v1(InputPlugin *plugin)
{
	InputPlugin *descriptor = ffaudio_eq_db_plugin();

	if (!descriptor || plugin != descriptor)
		return NULL;
	if (g_once_init_enter(&ffaudio_eq_db_once))
	{
		ffaudio_eq_db = (XmmsInputEqDbV1) {
			.magic = XMMS_INPUT_EQ_DB_V1_MAGIC,
			.version = XMMS_INPUT_EQ_DB_V1_VERSION,
			.struct_size = sizeof (XmmsInputEqDbV1),
			.plugin = descriptor,
			.set_eq_db = ffaudio_set_eq_db,
			.band_hz = ffaudio_eq_band_hz,
			.band_count = FFAUDIO_EQ_BANDS,
		};
		g_once_init_leave(&ffaudio_eq_db_once, 1);
	}
	return &ffaudio_eq_db;
}
