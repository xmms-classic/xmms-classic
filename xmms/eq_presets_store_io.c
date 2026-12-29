/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <math.h>
#include <string.h>
#include <strings.h>

#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "eq_gain.h"
#include "eq_presets.h"
#include "eq_presets_internal.h"
#include "eq_presets_store_internal.h"
#include "eq_store_format.h"

void eqp_store_snapshot_free(gpointer data)
{
	EqStoreSnapshot *snapshot = data;

	if (!snapshot)
		return;
	eqp_free_presets(snapshot->presets);
	g_free(snapshot->filename);
	g_free(snapshot->serialize_error);
	g_free(snapshot);
}

static gboolean read_record_gain(ConfigFile * cfgfile, const gchar * section,
				 const gchar * key, gboolean legacy,
				 gfloat * out)
{
	EqGainValueResult result;
	gdouble value = 0.0;

	result = eq_store_read_number(cfgfile, section, key, &value);
	if (result == EQ_GAIN_VALUE_MISSING)
	{
		*out = 0.0f;
		return TRUE;
	}
	if (result == EQ_GAIN_VALUE_INVALID)
		return FALSE;
	if (legacy)
		*out = (gfloat) value;
	else if (!eq_gain_clamp_db(value, out))
		return FALSE;
	return TRUE;
}

static void convert_legacy_presets(GList * list)
{
	GList *node;

	for (node = list; node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;
		gfloat db = 0.0f;
		gint i;

		if (!eq_gain_legacy_to_db(preset->preamp, &db))
			db = 0.0f;
		preset->preamp = db;
		for (i = 0; i < EQP_BANDS; i++)
		{
			db = 0.0f;
			if (!eq_gain_legacy_to_db(preset->bands[i], &db))
				db = 0.0f;
			preset->bands[i] = db;
		}
	}
}

gboolean eqp_store_parse_config(ConfigFile * cfgfile, gboolean manual,
				EqPresetParsed * out)
{
	gboolean legacy;
	gint p = 0;

	memset(out, 0, sizeof (*out));
	out->grouped = xmms_cfg_read_string(cfgfile, "Presets", "Grouped",
					    &out->unknown);
	g_free(out->unknown);
	out->unknown = NULL;
	out->format = eq_store_format_read(cfgfile, "Presets",
					   EQ_GAIN_FORMAT_PRESET_KEY,
					   &out->unknown);
	if (out->format == EQ_GAIN_FORMAT_UNKNOWN)
		return TRUE;
	legacy = out->format == EQ_GAIN_FORMAT_ABSENT;
	for (;;)
	{
		gchar section[21];
		gchar *name = NULL;
		EqPreset *preset;
		gboolean valid = TRUE;
		gint i;

		g_snprintf(section, sizeof (section), "Preset%d", p++);
		if (!xmms_cfg_read_string(cfgfile, "Presets", section, &name))
			break;
		preset = g_new0(EqPreset, 1);
		preset->name = name;
		xmms_cfg_read_string(cfgfile, name, "Group", &preset->group);
		if (!read_record_gain(cfgfile, name, "Preamp", legacy,
				      &preset->preamp))
			valid = FALSE;
		for (i = 0; i < EQP_BANDS; i++)
		{
			gchar band[8];

			g_snprintf(band, sizeof (band), "Band%d", i);
			if (!read_record_gain(cfgfile, name, band, legacy,
					      &preset->bands[i]))
				valid = FALSE;
		}
		if (!valid)
		{
			g_warning("Ignoring damaged equalizer preset '%s'",
				  preset->name);
			out->damaged = TRUE;
			g_free(preset->name);
			g_free(preset->group);
			g_free(preset);
			continue;
		}
		out->presets = g_list_prepend(out->presets, preset);
	}
	out->presets = g_list_reverse(out->presets);
	if (manual && !out->grouped && out->presets)
		eqp_apply_seed_groups(out->presets);
	if (legacy)
	{
		convert_legacy_presets(out->presets);
		if (manual && !out->grouped && out->presets)
			eqp_apply_seed_groups(out->presets);
	}
	return TRUE;
}

void eqp_store_parsed_clear(EqPresetParsed * parsed)
{
	if (!parsed)
		return;
	eqp_free_presets(parsed->presets);
	g_free(parsed->unknown);
	memset(parsed, 0, sizeof (*parsed));
}

ConfigFile *eqp_store_build_config(GList * list)
{
	ConfigFile *cfgfile = xmms_cfg_new();
	GList *node;
	gint p = 0;
	gint i;

	for (node = list; node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;
		gchar *tmp = g_strdup_printf("Preset%d", p++);

		xmms_cfg_write_string(cfgfile, "Presets", tmp, preset->name);
		g_free(tmp);
	}
	xmms_cfg_write_string(cfgfile, "Presets", "Grouped", "1");
	xmms_cfg_write_string(cfgfile, "Presets",
			      EQ_GAIN_FORMAT_PRESET_KEY,
			      EQ_GAIN_FORMAT_DB_V1_VALUE);
	for (node = list; node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		eq_store_write_gain(cfgfile, preset->name, "Preamp",
				    preset->preamp);
		if (preset->group)
			xmms_cfg_write_string(cfgfile, preset->name, "Group",
					      preset->group);
		for (i = 0; i < EQP_BANDS; i++)
		{
			gchar band[8];

			g_snprintf(band, sizeof (band), "Band%d", i);
			eq_store_write_gain(cfgfile, preset->name, band,
					    preset->bands[i]);
		}
	}
	return cfgfile;
}

static gchar *current_file_serialize(ConfigFile * cfg, gsize * length)
{
	return eq_store_config_serialize(cfg, length);
}

gchar *eqp_store_snapshot_serialize(gpointer data, gsize * length)
{
	EqStoreSnapshot *snapshot = data;
	ConfigFile *current = xmms_cfg_open_file(snapshot->filename);
	gboolean existed = current != NULL;
	gchar *unknown = NULL;
	EqGainFormat format = EQ_GAIN_FORMAT_ABSENT;
	gchar *buffer;

	g_free(snapshot->serialize_error);
	snapshot->serialize_error = NULL;
	if (current)
		format = eq_store_format_read(current, "Presets",
					      EQ_GAIN_FORMAT_PRESET_KEY,
					      &unknown);
	if (format == EQ_GAIN_FORMAT_UNKNOWN)
	{
		g_warning("Preserving equalizer preset store %s with "
			  "unsupported gain format '%s'",
			  snapshot->filename, unknown ? unknown : "");
		g_free(unknown);
		buffer = current_file_serialize(current, length);
		xmms_cfg_free(current);
		return buffer;
	}
	g_free(unknown);
	if (snapshot->migration)
	{
		EqPresetParsed parsed;

		if (!existed)
		{
			snapshot->serialize_error =
				g_strdup("preset migration target missing");
			return NULL;
		}
		if (format == EQ_GAIN_FORMAT_DB_V1)
		{
			buffer = current_file_serialize(current, length);
			xmms_cfg_free(current);
			return buffer;
		}
		eqp_store_parse_config(current, snapshot->manual, &parsed);
		if (parsed.format == EQ_GAIN_FORMAT_UNKNOWN)
		{
			g_free(parsed.unknown);
			buffer = current_file_serialize(current, length);
			xmms_cfg_free(current);
			return buffer;
		}
		if (parsed.damaged)
		{
			g_warning("Leaving damaged equalizer preset store %s "
				  "untouched", snapshot->filename);
			eqp_free_presets(parsed.presets);
			g_free(parsed.unknown);
			buffer = current_file_serialize(current, length);
			xmms_cfg_free(current);
			return buffer;
		}
		g_free(parsed.unknown);
		xmms_cfg_free(current);
		{
			gchar *error = NULL;

			if (!eq_store_ensure_backup(snapshot->filename,
						    &error))
			{
				snapshot->serialize_error = error;
				eqp_free_presets(parsed.presets);
				return NULL;
			}
		}
		{
			ConfigFile *out = eqp_store_build_config(parsed.presets);

			eqp_free_presets(parsed.presets);
			buffer = eq_store_config_serialize(out, length);
			xmms_cfg_free(out);
			return buffer;
		}
	}
	if (format == EQ_GAIN_FORMAT_ABSENT && existed)
	{
		gchar *error = NULL;

		if (!eq_store_ensure_backup(snapshot->filename, &error))
		{
			snapshot->serialize_error = error;
			xmms_cfg_free(current);
			return NULL;
		}
	}
	if (current)
		xmms_cfg_free(current);
	{
		ConfigFile *out = eqp_store_build_config(snapshot->presets);

		buffer = eq_store_config_serialize(out, length);
		xmms_cfg_free(out);
		return buffer;
	}
}
