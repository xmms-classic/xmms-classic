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
#include "eq_db.h"
#include "equalizer.h"
#include "xmms/eq_gain.h"
#include "xmms/input_eq_db.h"

InputPlugin *ffaudio_eq_db_plugin(void);

static gboolean ffaudio_plugin_set_eq_db(int on, gfloat preamp_db,
					 const gfloat *bands_db)
{
	gfloat preamp = 0.0f;
	gfloat bands[FFAUDIO_EQ_BANDS] = { 0 };

	if (on)
	{
		if (!bands_db || !eq_gain_clamp_db(preamp_db, &preamp))
			return FALSE;
		for (int i = 0; i < FFAUDIO_EQ_BANDS; i++)
			if (!eq_gain_clamp_db(bands_db[i], &bands[i]))
				return FALSE;
	}
	ffaudio_store_eq(on, preamp, bands);
	return TRUE;
}

void ffaudio_eq_set_legacy(int on, float preamp, float *bands)
{
	gfloat preamp_db;
	gfloat bands_db[FFAUDIO_EQ_BANDS];

	if (!on)
	{
		ffaudio_plugin_set_eq_db(FALSE, 0.0f, NULL);
		return;
	}
	if (!bands || !eq_gain_legacy_to_db(preamp, &preamp_db))
		return;
	for (int i = 0; i < FFAUDIO_EQ_BANDS; i++)
		if (!eq_gain_legacy_to_db(bands[i], &bands_db[i]))
			return;
	ffaudio_plugin_set_eq_db(TRUE, preamp_db, bands_db);
}

static gboolean ffaudio_eq_db_set(int on, gfloat preamp_db,
				  const gfloat *bands_db)
{
	return ffaudio_plugin_set_eq_db(on, preamp_db, bands_db);
}

static gboolean ffaudio_eq_db_get_band_hz(double *out)
{
	guint i;

	if (!out)
		return FALSE;
	for (i = 0; i < FFAUDIO_EQ_BANDS; i++)
		out[i] = ffaudio_eq_band_hz[i];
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
			.set_eq_db = ffaudio_eq_db_set,
			.get_band_hz = ffaudio_eq_db_get_band_hz,
			.band_count = FFAUDIO_EQ_BANDS,
		};
		g_once_init_leave(&ffaudio_eq_db_once, 1);
	}
	return &ffaudio_eq_db;
}
