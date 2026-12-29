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
#include <string.h>

#include <gmodule.h>

#include "eq_gain.h"
#include "input_eq_db.h"

gboolean input_eq_db_band_hz(const XmmsInputEqDbV1 *ext,
			     double out[XMMS_INPUT_EQ_DB_BANDS])
{
	double hz[XMMS_INPUT_EQ_DB_BANDS];
	guint i;

	if (!ext || !out || !ext->get_band_hz ||
	    ext->band_count != XMMS_INPUT_EQ_DB_BANDS)
		return FALSE;
	if (!ext->get_band_hz(hz))
		return FALSE;
	for (i = 0; i < XMMS_INPUT_EQ_DB_BANDS; i++)
		if (!isfinite(hz[i]) || hz[i] <= 0.0)
			return FALSE;
	memcpy(out, hz, sizeof (hz));
	return TRUE;
}

static gboolean valid_frequencies(const XmmsInputEqDbV1 *ext)
{
	double ignored[XMMS_INPUT_EQ_DB_BANDS];

	return input_eq_db_band_hz(ext, ignored);
}

const XmmsInputEqDbV1 *input_eq_db_lookup(InputPlugin *plugin)
{
	gpointer symbol = NULL;
	XmmsGetInputEqDbV1Func get_extension;
	const XmmsInputEqDbV1 *ext;

	if (!plugin || !plugin->handle)
		return NULL;
	if (!g_module_symbol(plugin->handle, "get_iplugin_eq_db_v1",
			     &symbol) || !symbol)
		return NULL;
	get_extension = (XmmsGetInputEqDbV1Func) symbol;
	ext = get_extension(plugin);
	if (!ext || ext->magic != XMMS_INPUT_EQ_DB_V1_MAGIC ||
	    ext->version != XMMS_INPUT_EQ_DB_V1_VERSION ||
	    ext->struct_size != sizeof (*ext) || ext->plugin != plugin ||
	    !ext->set_eq_db || !valid_frequencies(ext))
		return NULL;
	return ext;
}

gboolean input_plugin_set_eq_db(InputPlugin *plugin, int on, gfloat preamp_db,
				const gfloat *bands_db)
{
	const XmmsInputEqDbV1 *ext;
	gfloat preamp, bands[XMMS_INPUT_EQ_DB_BANDS];
	gfloat legacy_preamp, legacy_bands[XMMS_INPUT_EQ_DB_BANDS];
	guint i;

	if (!plugin || !bands_db)
		return FALSE;
	if (!eq_gain_clamp_db(preamp_db, &preamp))
		return FALSE;
	for (i = 0; i < XMMS_INPUT_EQ_DB_BANDS; i++)
		if (!eq_gain_clamp_db(bands_db[i], &bands[i]))
			return FALSE;
	ext = input_eq_db_lookup(plugin);
	if (ext)
		return ext->set_eq_db(on, preamp, bands);
	if (!plugin->set_eq)
		return FALSE;
	if (!eq_gain_db_to_legacy(preamp, &legacy_preamp))
		return FALSE;
	for (i = 0; i < XMMS_INPUT_EQ_DB_BANDS; i++)
		if (!eq_gain_db_to_legacy(bands[i], &legacy_bands[i]))
			return FALSE;
	plugin->set_eq(on, legacy_preamp, legacy_bands);
	return TRUE;
}
