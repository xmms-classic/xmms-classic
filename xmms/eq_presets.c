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
#include <strings.h>

#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "eq_gain.h"
#include "eq_presets.h"
#include "eq_presets_internal.h"
#include "eq_store_format.h"

static void eqp_free_preset(EqPreset * preset)
{
	g_free(preset->name);
	g_free(preset->group);
	g_free(preset);
}

void eqp_free_presets(GList * list)
{
	g_list_free_full(list, (GDestroyNotify) eqp_free_preset);
}

EqPreset *eqp_find_preset(GList * list, const gchar * name)
{
	GList *node;

	for (node = list; node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		if (!strcasecmp(preset->name, name))
			return preset;
	}
	return NULL;
}

GList *eqp_copy_presets(const GList * list)
{
	GList *copy = NULL;
	const GList *node;

	for (node = list; node; node = g_list_next(node))
	{
		const EqPreset *src = node->data;
		EqPreset *dst = g_new0(EqPreset, 1);

		dst->name = g_strdup(src->name);
		dst->group = g_strdup(src->group);
		dst->preamp = src->preamp;
		memcpy(dst->bands, src->bands, sizeof (dst->bands));
		copy = g_list_prepend(copy, dst);
	}
	return g_list_reverse(copy);
}

gboolean eqp_curve_matches(gfloat preamp_a,
			   const gfloat bands_a[EQP_BANDS], gfloat preamp_b,
			   const gfloat bands_b[EQP_BANDS])
{
	gint i;

	if (!(fabs((gdouble) preamp_a - (gdouble) preamp_b) <= 0.001))
		return FALSE;
	for (i = 0; i < EQP_BANDS; i++)
		if (!(fabs((gdouble) bands_a[i] -
			   (gdouble) bands_b[i]) <= 0.001))
			return FALSE;
	return TRUE;
}

gboolean eqp_write_winamp_eqf(const gchar * path, gfloat preamp,
			      const gfloat bands[EQP_BANDS])
{
	gchar name[257] = { 0 };
	FILE *file;
	gboolean ok = TRUE;
	guchar values[11];
	gint i;

	if (!eqp_eqf_encode_db(preamp, &values[10]))
		return FALSE;
	for (i = 0; i < EQP_BANDS; i++)
		if (!eqp_eqf_encode_db(bands[i], &values[i]))
			return FALSE;
	if ((file = fopen(path, "wb")) == NULL)
		return FALSE;
	memcpy(name, "Entry1", 6);
	if (fwrite("Winamp EQ library file v1.1\x1a!--", 1, 31, file) !=
	    31)
		ok = FALSE;
	if (ok && fwrite(name, 1, sizeof (name), file) != sizeof (name))
		ok = FALSE;
	if (ok && fwrite(values, 1, sizeof (values), file) !=
	    sizeof (values))
		ok = FALSE;
	if (fclose(file) != 0)
		ok = FALSE;
	return ok;
}

gboolean eqp_read_xmms_preset(ConfigFile * cfg, gfloat * preamp,
			      gfloat bands[EQP_BANDS])
{
	EqGainFormat format;
	gchar *unknown = NULL;
	gboolean legacy;
	gboolean any = FALSE;
	gfloat tmp_preamp;
	gfloat tmp_bands[EQP_BANDS];
	gint i;

	format = eq_store_format_read(cfg, "Equalizer preset",
				      EQ_GAIN_FORMAT_PRESET_KEY, &unknown);
	if (format == EQ_GAIN_FORMAT_UNKNOWN)
	{
		g_warning("Ignoring unsupported equalizer preset gain "
			  "format '%s'", unknown ? unknown : "");
		g_free(unknown);
		return FALSE;
	}
	g_free(unknown);
	legacy = format == EQ_GAIN_FORMAT_ABSENT;
	tmp_preamp = preamp ? *preamp : 0.0f;
	memcpy(tmp_bands, bands, sizeof (tmp_bands));
	if (preamp)
	{
		EqGainValueResult result = eq_store_read_gain(
			cfg, "Equalizer preset", "Preamp", legacy,
			&tmp_preamp);

		if (result == EQ_GAIN_VALUE_INVALID)
		{
			g_warning("Ignoring invalid equalizer preset Preamp");
			return FALSE;
		}
		if (result == EQ_GAIN_VALUE_VALID)
			any = TRUE;
	}
	for (i = 0; i < EQP_BANDS; i++)
	{
		gchar key[8];
		EqGainValueResult result;

		g_snprintf(key, sizeof (key), "Band%d", i);
		result = eq_store_read_gain(cfg, "Equalizer preset", key,
					    legacy, &tmp_bands[i]);
		if (result == EQ_GAIN_VALUE_INVALID)
		{
			g_warning("Ignoring invalid equalizer preset %s",
				  key);
			return FALSE;
		}
		if (result == EQ_GAIN_VALUE_VALID)
			any = TRUE;
	}
	if (!any)
		return FALSE;
	if (preamp)
		*preamp = tmp_preamp;
	memcpy(bands, tmp_bands, sizeof (tmp_bands));
	return TRUE;
}

gboolean eqp_read_xmms_preset_file(const gchar * path, gfloat * preamp,
				   gfloat bands[EQP_BANDS])
{
	ConfigFile *cfgfile;
	gboolean ok;

	if ((cfgfile = xmms_cfg_open_file((gchar *) path)) == NULL)
		return FALSE;
	ok = eqp_read_xmms_preset(cfgfile, preamp, bands);
	xmms_cfg_free(cfgfile);
	return ok;
}

gboolean eqp_write_xmms_preset(const gchar * path, gfloat preamp,
			       const gfloat bands[EQP_BANDS])
{
	ConfigFile *cfgfile;
	gboolean ok;
	gchar *error = NULL;
	gint i;

	cfgfile = xmms_cfg_new();
	xmms_cfg_write_string(cfgfile, "Equalizer preset",
			      EQ_GAIN_FORMAT_PRESET_KEY,
			      EQ_GAIN_FORMAT_DB_V1_VALUE);
	eq_store_write_gain(cfgfile, "Equalizer preset", "Preamp", preamp);
	for (i = 0; i < EQP_BANDS; i++)
	{
		gchar tmp[8];

		g_snprintf(tmp, sizeof (tmp), "Band%d", i);
		eq_store_write_gain(cfgfile, "Equalizer preset", tmp,
				    bands[i]);
	}
	ok = eq_store_write_config_atomic(cfgfile, path, &error);
	if (!ok)
		g_warning("Unable to write equalizer preset %s: %s", path,
			  error ? error : "write failed");
	g_free(error);
	xmms_cfg_free(cfgfile);
	return ok;
}

gboolean eqp_store_load_auto(const EqPresetStore * store, const gchar * filename,
			     const gchar * extension, const gchar * default_file,
			     gfloat * preamp, gfloat bands[EQP_BANDS])
{
	gchar *presetfilename;
	gboolean loaded = FALSE;

	g_return_val_if_fail(filename != NULL, FALSE);

	presetfilename = g_strdup_printf("%s.%s", filename,
					 extension ? extension : "");
	if (extension && extension[0] &&
	    eqp_read_xmms_preset_file(presetfilename, preamp, bands))
		loaded = TRUE;
	else
	{
		gchar *directory = g_path_get_dirname(filename);
		gchar *defaultpath;

		defaultpath = g_strdup_printf("%s/%s", directory,
					      default_file ? default_file : "");
		g_free(directory);
		g_free(presetfilename);
		presetfilename = defaultpath;

		if (default_file && default_file[0] &&
		    eqp_read_xmms_preset_file(presetfilename, preamp, bands))
			loaded = TRUE;
		else
		{
			EqPreset *preset;
			gchar *base;
			gint i;

			base = g_path_get_basename(filename);
			preset = eqp_store_find(store, TRUE, base);
			if (!preset)
				preset = eqp_store_find(store, FALSE,
							"Default");
			g_free(base);

			if (preset)
			{
				*preamp = preset->preamp;
				for (i = 0; i < EQP_BANDS; i++)
					bands[i] = preset->bands[i];
				loaded = TRUE;
			}
		}
	}
	g_free(presetfilename);

	return loaded;
}
