/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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
#include <glib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "eq_gain.h"
#include "eq_presets.h"
#include "eq_presets_internal.h"

/* Winamp default bytes from the Winamp 5.111 Build 143 library preserved
 * by Webamp (presets/winamp.q1). Names, groups, and the historical table
 * follow Dave King's 2006 XMMS conversion, which rounded values through
 * XMMS 1.2.10 sliders
 * (wiki.daveking.com, "XMMS Equalizer Presets from WinAmp").
 */
typedef struct
{
	const gchar *name;
	guchar bands[EQP_BANDS];
}
EqpWinampSeed;

static const EqpWinampSeed eqp_winamp_seeds[] =
{
	{"Classical", {31, 31, 31, 31, 31, 31, 44, 44, 44, 48}},
	{"Club", {31, 31, 26, 22, 22, 22, 26, 31, 31, 31}},
	{"Dance", {16, 20, 28, 32, 32, 42, 44, 44, 32, 32}},
	{"Full Bass & Treble", {20, 22, 31, 44, 40, 29, 18, 14, 12, 12}},
	{"Full Bass", {16, 16, 16, 22, 29, 39, 46, 49, 50, 50}},
	{"Full Treble", {48, 48, 48, 39, 27, 14, 6, 6, 6, 4}},
	{"Laptop Speakers/Headphones",
	 {24, 14, 23, 38, 36, 29, 24, 16, 11, 8}},
	{"Large Hall", {15, 15, 22, 22, 31, 40, 40, 40, 31, 31}},
	{"Live", {40, 31, 25, 23, 22, 22, 25, 27, 27, 28}},
	{"Party", {20, 20, 31, 31, 31, 31, 31, 31, 20, 20}},
	{"Pop", {35, 24, 20, 19, 23, 34, 36, 36, 35, 35}},
	{"Reggae", {31, 31, 33, 42, 31, 21, 21, 31, 31, 31}},
	{"Rock", {19, 24, 41, 45, 38, 25, 17, 14, 14, 14}},
	{"Ska", {36, 40, 39, 33, 25, 22, 17, 16, 14, 16}},
	{"Soft Rock", {25, 25, 28, 33, 39, 41, 38, 33, 27, 17}},
	{"Soft", {24, 29, 34, 36, 34, 25, 18, 16, 14, 12}},
	{"Techno", {19, 22, 31, 41, 40, 31, 19, 16, 16, 17}}
};

typedef struct
{
	const gchar *name;
	gfloat bands[EQP_BANDS];
}
EqpWinampHistorical;

static const EqpWinampHistorical eqp_winamp_historical[] =
{
	{"Classical", {0, 0, 0, 0, 0, 0, -7.2f, -7.2f, -7.2f, -9.6f}},
	{"Club", {0, 0, 3.2f, 5.6f, 5.6f, 5.6f, 3.2f, 0, 0, 0}},
	{"Dance", {9.6f, 7.2f, 2.4f, 0, 0, -5.6f, -7.2f, -7.2f, 0, 0}},
	{"Full Bass & Treble",
	 {7.2f, 5.6f, 0, -7.2f, -4.8f, 1.6f, 8.0f, 11.2f, 12.0f, 12.0f}},
	{"Full Bass",
	 {9.6f, 9.6f, 9.6f, 5.6f, 1.6f, -4.0f, -8.0f, -10.4f, -11.2f, -11.2f}},
	{"Full Treble",
	 {-9.6f, -9.6f, -9.6f, -4.0f, 2.4f, 11.2f, 16.0f, 16.0f, 16.0f, 16.8f}},
	{"Laptop Speakers/Headphones",
	 {4.8f, 11.2f, 5.6f, -3.2f, -2.4f, 1.6f, 4.8f, 9.6f, 12.8f, 14.4f}},
	{"Large Hall",
	 {10.4f, 10.4f, 5.6f, 5.6f, 0, -4.8f, -4.8f, -4.8f, 0, 0}},
	{"Live",
	 {-4.8f, 0, 4.0f, 5.6f, 5.6f, 5.6f, 4.0f, 2.4f, 2.4f, 2.4f}},
	{"Party", {7.2f, 7.2f, 0, 0, 0, 0, 0, 0, 7.2f, 7.2f}},
	{"Pop",
	 {-1.6f, 4.8f, 7.2f, 8.0f, 5.6f, 0, -2.4f, -2.4f, -1.6f, -1.6f}},
	{"Reggae", {0, 0, 0, -5.6f, 0, 6.4f, 6.4f, 0, 0, 0}},
	{"Rock",
	 {8.0f, 4.8f, -5.6f, -8.0f, -3.2f, 4.0f, 8.8f, 11.2f, 11.2f, 11.2f}},
	{"Ska",
	 {-2.4f, -4.8f, -4.0f, 0, 4.0f, 5.6f, 8.8f, 9.6f, 11.2f, 9.6f}},
	{"Soft Rock", {4.0f, 4.0f, 2.4f, 0, -4.0f, -5.6f, -3.2f, 0, 2.4f, 8.8f}},
	{"Soft",
	 {4.8f, 1.6f, 0, -2.4f, 0, 4.0f, 8.0f, 9.6f, 11.2f, 12.0f}},
	{"Techno", {8.0f, 5.6f, 0, -5.6f, -4.8f, 0, 8.0f, 9.6f, 9.6f, 8.8f}}
};

gfloat eqp_eqf_decode_byte(guchar value)
{
	if (value == 31)
		return 0.0f;
	return (gfloat) ((31.5 - (gdouble) value) * (12.0 / 31.5));
}

gboolean eqp_eqf_encode_db(gfloat db, guchar *out)
{
	gfloat clamped;
	gdouble scaled;

	if (!out || !eq_gain_clamp_db(db, &clamped))
		return FALSE;
	if (clamped == 0.0f)
	{
		*out = 31;
		return TRUE;
	}
	scaled = 31.5 - (gdouble) clamped * (31.5 / 12.0);
	*out = (guchar) lround(scaled);
	return TRUE;
}

GList *eqp_winamp_presets(void)
{
	GList *list = NULL;
	gint i, band;

	for (i = 0; i < (gint) G_N_ELEMENTS(eqp_winamp_seeds); i++)
	{
		EqPreset *preset = g_malloc0(sizeof (EqPreset));

		preset->name = g_strdup(eqp_winamp_seeds[i].name);
		preset->group = g_strdup(EQP_WINAMP_GROUP);
		preset->preamp = eqp_eqf_decode_byte(31);
		for (band = 0; band < EQP_BANDS; band++)
			preset->bands[band] = eqp_eqf_decode_byte(
				eqp_winamp_seeds[i].bands[band]);
		list = g_list_prepend(list, preset);
	}
	return g_list_reverse(list);
}

GList *eqp_winamp_historical_presets(void)
{
	GList *list = NULL;
	gint i, band;

	for (i = 0; i < (gint) G_N_ELEMENTS(eqp_winamp_historical); i++)
	{
		EqPreset *preset = g_malloc0(sizeof (EqPreset));

		preset->name = g_strdup(eqp_winamp_historical[i].name);
		preset->group = g_strdup(EQP_WINAMP_GROUP);
		preset->preamp = 0.0f;
		for (band = 0; band < EQP_BANDS; band++)
			preset->bands[band] =
				eqp_winamp_historical[i].bands[band];
		list = g_list_prepend(list, preset);
	}
	return g_list_reverse(list);
}

gboolean eqp_parse_winamp_eqf(FILE * file, GList **presets)
{
	gchar header[31];
	GList *list = NULL;

	if (!presets)
		return FALSE;
	*presets = NULL;
	if (!file || fread(header, 1, sizeof (header), file) !=
	    sizeof (header) ||
	    memcmp(header, "Winamp EQ library file v1.1", 27) != 0)
		return FALSE;
	for (;;)
	{
		gchar name[257];
		guchar values[11];
		EqPreset *preset;
		gsize count;
		gint i;

		count = fread(name, 1, sizeof (name), file);
		if (count == 0 && feof(file))
			break;
		if (count != sizeof (name) || name[0] == '\0' ||
		    !memchr(name, '\0', sizeof (name)))
			goto fail;
		if (fread(values, 1, sizeof (values), file) !=
		    sizeof (values))
			goto fail;
		for (i = 0; i < 11; i++)
			if (values[i] > 63)
				goto fail;
		preset = g_new0(EqPreset, 1);
		preset->name = g_strdup(name);
		preset->preamp = eqp_eqf_decode_byte(values[10]);
		for (i = 0; i < EQP_BANDS; i++)
			preset->bands[i] = eqp_eqf_decode_byte(values[i]);
		list = g_list_prepend(list, preset);
	}
	*presets = g_list_reverse(list);
	return TRUE;
fail:
	eqp_free_presets(list);
	return FALSE;
}

GList *eqp_import_winamp_eqf(FILE * file)
{
	GList *list = NULL;

	if (!eqp_parse_winamp_eqf(file, &list))
		return NULL;
	return list;
}

gboolean eqp_read_winamp_eqf(FILE * file, gfloat * preamp,
			     gfloat bands[EQP_BANDS])
{
	GList *list = NULL;
	EqPreset *preset;

	if (!eqp_parse_winamp_eqf(file, &list) || !list)
	{
		eqp_free_presets(list);
		return FALSE;
	}
	preset = list->data;
	*preamp = preset->preamp;
	memcpy(bands, preset->bands, sizeof (preset->bands));
	eqp_free_presets(list);
	return TRUE;
}
