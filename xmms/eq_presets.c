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
#include <strings.h>

#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "eq_presets.h"

struct EqPresetStore
{
	GList *presets;
	GList *auto_presets;
};

static void eqp_free_presets(GList * list)
{
	GList *node;

	for (node = list; node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		g_free(preset->name);
		g_free(preset);
	}
	g_list_free(list);
}

static EqPreset *eqp_find_preset(GList * list, const gchar * name)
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

static gboolean eqp_user_file_exists(const gchar * fname)
{
	gchar *filename;
	gboolean exists;

	filename = xmms_user_path(fname);
	exists = g_file_test(filename, G_FILE_TEST_IS_REGULAR);
	g_free(filename);

	return exists;
}

static GList *eqp_read_preset_file(const gchar * fname)
{
	gchar *filename, *name;
	ConfigFile *cfgfile;
	GList *list = NULL;
	gint i, p = 0;
	EqPreset *preset;

	filename = xmms_user_path(fname);
	if ((cfgfile = xmms_cfg_open_file(filename)) == NULL)
	{
		g_free(filename);
		return NULL;
	}
	g_free(filename);

	for (;;)
	{
		gchar section[21];

		g_snprintf(section, sizeof (section), "Preset%d", p++);
		if (xmms_cfg_read_string(cfgfile, "Presets", section, &name))
		{
			preset = g_malloc0(sizeof (EqPreset));
			preset->name = name;
			xmms_cfg_read_float(cfgfile, name, "Preamp",
					    &preset->preamp);
			for (i = 0; i < EQP_BANDS; i++)
			{
				gchar band[7];

				g_snprintf(band, sizeof (band), "Band%d", i);
				xmms_cfg_read_float(cfgfile, name, band,
						    &preset->bands[i]);
			}
			list = g_list_prepend(list, preset);
		}
		else
			break;
	}
	list = g_list_reverse(list);
	xmms_cfg_free(cfgfile);
	return list;
}

static void eqp_write_preset_file(GList * list, const gchar * fname)
{
	gchar *filename, *tmp;
	gint i, p;
	EqPreset *preset;
	ConfigFile *cfgfile;
	GList *node;

	cfgfile = xmms_cfg_new();
	p = 0;
	node = list;
	while (node)
	{
		preset = node->data;
		tmp = g_strdup_printf("Preset%d", p++);
		xmms_cfg_write_string(cfgfile, "Presets", tmp, preset->name);
		g_free(tmp);
		xmms_cfg_write_float(cfgfile, preset->name, "Preamp",
				     preset->preamp);
		for (i = 0; i < EQP_BANDS; i++)
		{
			tmp = g_strdup_printf("Band%d\n", i);
			xmms_cfg_write_float(cfgfile, preset->name, tmp,
					     preset->bands[i]);
			g_free(tmp);
		}
		node = g_list_next(node);
	}
	filename = xmms_user_path(fname);
	xmms_cfg_write_file(cfgfile, filename);
	xmms_cfg_free(cfgfile);
	g_free(filename);
}

static GList *eqp_delete_group(GList * list, const gchar * name,
			       const gchar * fname)
{
	EqPreset *preset;
	GList *node;

	if ((preset = eqp_find_preset(list, name)) &&
	    (node = g_list_find(list, preset)))
	{
		list = g_list_remove_link(list, node);
		g_free(preset->name);
		g_free(preset);
		g_list_free_1(node);

		eqp_write_preset_file(list, fname);
	}

	return list;
}

static GList *eqp_save_group(GList * list, const gchar * name,
			     const gchar * fname, gfloat preamp,
			     const gfloat bands[EQP_BANDS])
{
	gint i;
	EqPreset *preset;

	if (!(preset = eqp_find_preset(list, name)))
	{
		preset = g_malloc(sizeof (EqPreset));
		preset->name = g_strdup(name);
		list = g_list_append(list, preset);
	}

	preset->preamp = preamp;
	for (i = 0; i < EQP_BANDS; i++)
		preset->bands[i] = bands[i];

	eqp_write_preset_file(list, fname);

	return list;
}

EqPresetStore *eqp_store_new(void)
{
	return g_new0(EqPresetStore, 1);
}

void eqp_store_free(EqPresetStore * store)
{
	if (!store)
		return;

	eqp_free_presets(store->presets);
	eqp_free_presets(store->auto_presets);
	g_free(store);
}

void eqp_store_load(EqPresetStore * store)
{
	g_return_if_fail(store != NULL);

	eqp_free_presets(store->presets);
	eqp_free_presets(store->auto_presets);
	store->presets = eqp_read_preset_file("eq.preset");
	if (!store->presets && !eqp_user_file_exists("eq.preset"))
		store->presets = eqp_winamp_presets();
	store->auto_presets = eqp_read_preset_file("eq.auto_preset");
}

const GList *eqp_store_list(const EqPresetStore * store, gboolean automatic)
{
	g_return_val_if_fail(store != NULL, NULL);

	return automatic ? store->auto_presets : store->presets;
}

EqPreset *eqp_store_find(const EqPresetStore * store, gboolean automatic,
			 const gchar * name)
{
	if (!store)
		return NULL;

	return eqp_find_preset(automatic ? store->auto_presets : store->presets,
			       name);
}

void eqp_store_save(EqPresetStore * store, gboolean automatic,
		    const gchar * name, gfloat preamp,
		    const gfloat bands[EQP_BANDS])
{
	g_return_if_fail(store != NULL);

	if (automatic)
		store->auto_presets = eqp_save_group(store->auto_presets, name,
						    "eq.auto_preset", preamp,
						    bands);
	else
		store->presets = eqp_save_group(store->presets, name, "eq.preset",
					       preamp, bands);
}

void eqp_store_delete(EqPresetStore * store, gboolean automatic,
		      const gchar * name)
{
	g_return_if_fail(store != NULL);

	if (automatic)
		store->auto_presets = eqp_delete_group(store->auto_presets,
						      name, "eq.auto_preset");
	else
		store->presets = eqp_delete_group(store->presets, name,
						 "eq.preset");
}

void eqp_store_rename(EqPresetStore * store, gboolean automatic,
		      const gchar * old, const gchar * name)
{
	GList **listp;
	const gchar *fname;
	EqPreset *preset;

	g_return_if_fail(store != NULL);
	g_return_if_fail(old != NULL);
	g_return_if_fail(name != NULL && name[0]);

	listp = automatic ? &store->auto_presets : &store->presets;
	fname = automatic ? "eq.auto_preset" : "eq.preset";

	if (!(preset = eqp_find_preset(*listp, old)) ||
	    eqp_find_preset(*listp, name))
		return;

	g_free(preset->name);
	preset->name = g_strdup(name);
	eqp_write_preset_file(*listp, fname);
}

void eqp_store_import_winamp(EqPresetStore * store, FILE * file)
{
	g_return_if_fail(store != NULL);

	store->presets = g_list_concat(store->presets,
				       eqp_import_winamp_eqf(file));
	eqp_write_preset_file(store->presets, "eq.preset");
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
			preset = g_malloc(sizeof (EqPreset));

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

gboolean eqp_write_winamp_eqf(const gchar * path, gfloat preamp,
			      const gfloat bands[EQP_BANDS])
{
	gchar name[257];
	FILE *file;
	gint i;
	guchar values[11];

	if ((file = fopen(path, "wb")) == NULL)
		return FALSE;

	fwrite("Winamp EQ library file v1.1\x1a!--", 1, 31, file);
	memset(name, 0, sizeof (name));
	strcpy(name, "Entry1");
	fwrite(name, 1, 257, file);
	for (i = 0; i < EQP_BANDS; i++)
		values[i] = 63 - (((bands[i] + 20) * 63) / 40);
	values[10] = 63 - (((preamp + 20) * 63) / 40);
	fwrite(values, 1, 11, file);
	fclose(file);

	return TRUE;
}

gboolean eqp_read_xmms_preset(ConfigFile * cfg, gfloat * preamp,
			      gfloat bands[EQP_BANDS])
{
	gfloat val;
	gint i;
	gboolean read = FALSE;

	if (xmms_cfg_read_float(cfg, "Equalizer preset", "Preamp", &val))
	{
		*preamp = val;
		read = TRUE;
	}
	for (i = 0; i < EQP_BANDS; i++)
	{
		gchar tmp[7];

		g_snprintf(tmp, sizeof (tmp), "Band%d", i);
		if (xmms_cfg_read_float(cfg, "Equalizer preset", tmp, &val))
		{
			bands[i] = val;
			read = TRUE;
		}
	}

	return read;
}

gboolean eqp_read_xmms_preset_file(const gchar * path, gfloat * preamp,
				   gfloat bands[EQP_BANDS])
{
	ConfigFile *cfgfile;

	if ((cfgfile = xmms_cfg_open_file((gchar *) path)) == NULL)
		return FALSE;

	eqp_read_xmms_preset(cfgfile, preamp, bands);
	xmms_cfg_free(cfgfile);

	return TRUE;
}

gboolean eqp_write_xmms_preset(const gchar * path, gfloat preamp,
			       const gfloat bands[EQP_BANDS])
{
	ConfigFile *cfgfile;
	gint i;

	cfgfile = xmms_cfg_new();
	xmms_cfg_write_float(cfgfile, "Equalizer preset", "Preamp", preamp);
	for (i = 0; i < EQP_BANDS; i++)
	{
		gchar tmp[7];

		g_snprintf(tmp, sizeof (tmp), "Band%d", i);
		xmms_cfg_write_float(cfgfile, "Equalizer preset", tmp, bands[i]);
	}
	xmms_cfg_write_file(cfgfile, (gchar *) path);
	xmms_cfg_free(cfgfile);

	return TRUE;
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
			preset = eqp_find_preset(store->auto_presets, base);
			if (!preset)
				preset = eqp_find_preset(store->presets,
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
