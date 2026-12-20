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
#include <stdio.h>
#include <string.h>

#include "eq_presets.h"

/* Winamp preset values converted to the XMMS format by Dave King (Dlk)
 * in 2006 (wiki.daveking.com, "XMMS Equalizer Presets from WinAmp").
 */
typedef struct
{
	const gchar *name;
	gfloat bands[EQP_BANDS];
}
EqpWinampDefault;

static const EqpWinampDefault eqp_winamp_defaults[] =
{
	{"Classical",		{0, 0, 0, 0, 0, 0, -7.2f, -7.2f, -7.2f, -9.6f}},
	{"Club",		{0, 0, 3.2f, 5.6f, 5.6f, 5.6f, 3.2f, 0, 0, 0}},
	{"Dance",		{9.6f, 7.2f, 2.4f, 0, 0, -5.6f, -7.2f, -7.2f, 0, 0}},
	{"Full Bass & Treble",	{7.2f, 5.6f, 0, -7.2f, -4.8f, 1.6f, 8.0f, 11.2f, 12.0f, 12.0f}},
	{"Full Bass",		{9.6f, 9.6f, 9.6f, 5.6f, 1.6f, -4.0f, -8.0f, -10.4f, -11.2f, -11.2f}},
	{"Full Treble",		{-9.6f, -9.6f, -9.6f, -4.0f, 2.4f, 11.2f, 16.0f, 16.0f, 16.0f, 16.8f}},
	{"Laptop Speakers/Headphones",	{4.8f, 11.2f, 5.6f, -3.2f, -2.4f, 1.6f, 4.8f, 9.6f, 12.8f, 14.4f}},
	{"Large Hall",		{10.4f, 10.4f, 5.6f, 5.6f, 0, -4.8f, -4.8f, -4.8f, 0, 0}},
	{"Live",		{-4.8f, 0, 4.0f, 5.6f, 5.6f, 5.6f, 4.0f, 2.4f, 2.4f, 2.4f}},
	{"Party",		{7.2f, 7.2f, 0, 0, 0, 0, 0, 0, 7.2f, 7.2f}},
	{"Pop",			{-1.6f, 4.8f, 7.2f, 8.0f, 5.6f, 0, -2.4f, -2.4f, -1.6f, -1.6f}},
	{"Reggae",		{0, 0, 0, -5.6f, 0, 6.4f, 6.4f, 0, 0, 0}},
	{"Rock",		{8.0f, 4.8f, -5.6f, -8.0f, -3.2f, 4.0f, 8.8f, 11.2f, 11.2f, 11.2f}},
	{"Ska",			{-2.4f, -4.8f, -4.0f, 0, 4.0f, 5.6f, 8.8f, 9.6f, 11.2f, 9.6f}},
	{"Soft Rock",		{4.0f, 4.0f, 2.4f, 0, -4.0f, -5.6f, -3.2f, 0, 2.4f, 8.8f}},
	{"Soft",		{4.8f, 1.6f, 0, -2.4f, 0, 4.0f, 8.0f, 9.6f, 11.2f, 12.0f}},
	{"Techno",		{8.0f, 5.6f, 0, -5.6f, -4.8f, 0, 8.0f, 9.6f, 9.6f, 8.8f}}
};

GList *eqp_winamp_presets(void)
{
	GList *list = NULL;
	gint i, band;

	for (i = 0; i < (gint) G_N_ELEMENTS(eqp_winamp_defaults); i++)
	{
		EqPreset *preset = g_malloc0(sizeof (EqPreset));

		preset->name = g_strdup(eqp_winamp_defaults[i].name);
		preset->group = g_strdup(EQP_WINAMP_GROUP);
		preset->preamp = 0.0f;
		for (band = 0; band < EQP_BANDS; band++)
			preset->bands[band] =
				eqp_winamp_defaults[i].bands[band];
		list = g_list_prepend(list, preset);
	}

	return g_list_reverse(list);
}

static gfloat eqf_decode(gint value, gfloat divisor)
{
	return 20.0 - ((value * 40.0) / divisor);
}

GList *eqp_import_winamp_eqf(FILE * file)
{
	gchar header[31] = { 0 };
	gchar tmp[257] = { 0 };
	gchar bands[11] = { 0 };
	gint i = 0;
	GList *list = NULL;
	EqPreset *preset;

	(void) fread(header, 1, 31, file);
	if (!strncmp(header, "Winamp EQ library file v1.1", 27))
	{
		while (fread(tmp, 1, 257, file))
		{
			preset = g_malloc0(sizeof (EqPreset));

			(void) fread(bands, 1, 11, file);

			preset->name = g_strdup(tmp);
			preset->preamp = eqf_decode(bands[10], 64.0);

			for (i = 0; i < EQP_BANDS; i++)
				preset->bands[i] =
					eqf_decode(bands[i], 64.0);

			list = g_list_prepend(list, preset);
		}
	}

	list = g_list_reverse(list);
	return list;
}

gboolean eqp_read_winamp_eqf(FILE * file, gfloat * preamp,
			     gfloat bands[EQP_BANDS])
{
	gchar header[31] = { 0 };
	guchar values[11] = { 0 };
	gint i;

	(void) fread(header, 1, 31, file);
	if (strncmp(header, "Winamp EQ library file v1.1", 27))
		return FALSE;
	if (fseek(file, 257, SEEK_CUR) == -1)
		return FALSE;
	if (fread(values, 1, 11, file) != 11)
		return FALSE;

	*preamp = eqf_decode(values[10], 63.0);
	for (i = 0; i < EQP_BANDS; i++)
		bands[i] = eqf_decode(values[i], 64.0);

	return TRUE;
}
