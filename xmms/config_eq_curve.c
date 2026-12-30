/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <string.h>

#include "config_eq_curve.h"

#define CURVE_KEY_COUNT (CONFIG_EQ_BANDS + 2)

static void curve_key_name(gint index, gchar key[24])
{
	if (index == 0)
		g_strlcpy(key, EQ_GAIN_FORMAT_CONFIG_KEY, 24);
	else if (index == 1)
		g_strlcpy(key, "equalizer_preamp", 24);
	else
		g_snprintf(key, 24, "equalizer_band%d", index - 2);
}

static void curve_keys(gchar keys[CURVE_KEY_COUNT][24])
{
	gint i;

	for (i = 0; i < CURVE_KEY_COUNT; i++)
		curve_key_name(i, keys[i]);
}

void config_eq_curve_read(ConfigFile * cfg, ConfigEqCurve * curve)
{
	gchar keys[CURVE_KEY_COUNT][24];
	gint i;

	memset(curve, 0, sizeof (*curve));
	curve->format = eq_store_format_read(cfg, "xmms",
					     EQ_GAIN_FORMAT_CONFIG_KEY,
					     &curve->unknown);
	if (curve->format == EQ_GAIN_FORMAT_UNKNOWN)
		return;
	curve_keys(keys);
	for (i = 1; i < CURVE_KEY_COUNT; i++)
	{
		gfloat value = 0.0f;
		EqGainValueResult result;

		result = eq_store_read_gain(cfg, "xmms", keys[i],
					    curve->format ==
					    EQ_GAIN_FORMAT_ABSENT, &value);
		if (result == EQ_GAIN_VALUE_INVALID)
			g_warning("Ignoring invalid equalizer setting %s",
				  keys[i]);
		if (i == 1)
			curve->preamp = value;
		else
			curve->bands[i - 2] = value;
	}
}

void config_eq_curve_write(ConfigFile * cfg, gfloat preamp,
			   const gfloat bands[CONFIG_EQ_BANDS])
{
	gchar keys[CURVE_KEY_COUNT][24];
	gint i;

	curve_keys(keys);
	xmms_cfg_write_string(cfg, "xmms", keys[0],
			      EQ_GAIN_FORMAT_DB_V1_VALUE);
	eq_store_write_gain(cfg, "xmms", keys[1], preamp);
	for (i = 0; i < CONFIG_EQ_BANDS; i++)
		eq_store_write_gain(cfg, "xmms", keys[i + 2], bands[i]);
}

gboolean config_eq_curve_values_equal(gfloat a,
				      const gfloat ab[CONFIG_EQ_BANDS],
				      gfloat b,
				      const gfloat bb[CONFIG_EQ_BANDS])
{
	gint i;

	if (a != b)
		return FALSE;
	for (i = 0; i < CONFIG_EQ_BANDS; i++)
		if (ab[i] != bb[i])
			return FALSE;
	return TRUE;
}

gboolean config_eq_is_curve_key(const gchar * section, const gchar * key)
{
	gchar keys[CURVE_KEY_COUNT][24];
	gint i;

	if (g_strcmp0(section, "xmms") != 0)
		return FALSE;
	curve_keys(keys);
	for (i = 0; i < CURVE_KEY_COUNT; i++)
		if (g_strcmp0(key, keys[i]) == 0)
			return TRUE;
	return FALSE;
}

void config_eq_curve_record_order(GHashTable * orders,
				  const ConfigEditOrder * order)
{
	gchar keys[CURVE_KEY_COUNT][24];
	gint i;

	if (!orders || !order)
		return;
	curve_keys(keys);
	for (i = 0; i < CURVE_KEY_COUNT; i++)
		config_edit_order_table_put_max(orders, "xmms", keys[i],
						order);
}

static gboolean journal_curve_matches(ConfigFile * journal,
				      EqGainFormat format, gfloat preamp,
				      const gfloat bands[CONFIG_EQ_BANDS])
{
	ConfigEqCurve current;
	gboolean match;

	config_eq_curve_read(journal, &current);
	match = current.format == format &&
		format != EQ_GAIN_FORMAT_UNKNOWN &&
		config_eq_curve_values_equal(current.preamp, current.bands,
					     preamp, bands);
	g_free(current.unknown);
	return match;
}

ConfigEditOrder *config_eq_curve_saved_order(const gchar * filename,
					     EqGainFormat format,
					     gfloat preamp,
					     const gfloat bands[CONFIG_EQ_BANDS])
{
	gchar keys[CURVE_KEY_COUNT][24];
	gchar *journal_path;
	ConfigFile *journal;
	GHashTable *orders;
	const ConfigEditOrder *best = NULL;
	ConfigEditOrder *copy = NULL;
	gint i;

	if (!filename)
		return NULL;
	journal_path = g_strconcat(filename, ".sync", NULL);
	journal = xmms_cfg_open_file(journal_path);
	g_free(journal_path);
	if (!journal)
		return NULL;
	if (!journal_curve_matches(journal, format, preamp, bands))
	{
		xmms_cfg_free(journal);
		return NULL;
	}
	orders = config_edit_order_journal_read(journal);
	curve_keys(keys);
	for (i = 0; i < CURVE_KEY_COUNT; i++)
	{
		const ConfigEditOrder *order =
			config_edit_order_table_get(orders, "xmms", keys[i]);

		if (order && (!best ||
			      config_edit_order_compare(order, best) > 0))
			best = order;
	}
	if (best)
		copy = config_edit_order_copy(best);
	g_hash_table_destroy(orders);
	xmms_cfg_free(journal);
	return copy;
}
