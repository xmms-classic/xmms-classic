/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <string.h>

#include "config_eq.h"
#include "eq_gain.h"
#include "eq_store_format.h"

typedef struct
{
	EqGainFormat format;
	gchar *unknown;
	gfloat preamp;
	gfloat bands[CONFIG_EQ_BANDS];
}
CurrentGains;

static struct
{
	gboolean baseline_valid;
	gboolean baseline_legacy;
	gfloat baseline_preamp;
	gfloat baseline_bands[CONFIG_EQ_BANDS];
	gboolean own_valid;
	gfloat own_preamp;
	gfloat own_bands[CONFIG_EQ_BANDS];
	gboolean rejected_valid;
	gfloat rejected_preamp;
	gfloat rejected_bands[CONFIG_EQ_BANDS];
	gboolean blocked;
}
state;

G_LOCK_DEFINE_STATIC(config_eq_state);

static gboolean gains_equal(gfloat a, const gfloat ab[CONFIG_EQ_BANDS],
			    gfloat b, const gfloat bb[CONFIG_EQ_BANDS])
{
	gint i;

	if (a != b)
		return FALSE;
	for (i = 0; i < CONFIG_EQ_BANDS; i++)
		if (ab[i] != bb[i])
			return FALSE;
	return TRUE;
}

static void eq_keys(gchar key[24], gint band)
{
	if (band < 0)
		g_strlcpy(key, "equalizer_preamp", 24);
	else
		g_snprintf(key, 24, "equalizer_band%d", band);
}

static void write_section_gains(ConfigFile * cfg, gfloat preamp,
				const gfloat bands[CONFIG_EQ_BANDS])
{
	gchar key[24];
	gint i;

	xmms_cfg_write_string(cfg, "xmms", EQ_GAIN_FORMAT_CONFIG_KEY,
			      EQ_GAIN_FORMAT_DB_V1_VALUE);
	eq_keys(key, -1);
	eq_store_write_gain(cfg, "xmms", key, preamp);
	for (i = 0; i < CONFIG_EQ_BANDS; i++)
	{
		eq_keys(key, i);
		eq_store_write_gain(cfg, "xmms", key, bands[i]);
	}
}

static void read_current(ConfigFile * cfg, CurrentGains * current)
{
	gchar key[24];
	gint i;

	memset(current, 0, sizeof (*current));
	current->format = eq_store_format_read(cfg, "xmms",
					       EQ_GAIN_FORMAT_CONFIG_KEY,
					       &current->unknown);
	if (current->format == EQ_GAIN_FORMAT_UNKNOWN)
	{
		current->preamp = 0.0f;
		return;
	}
	for (i = -1; i < CONFIG_EQ_BANDS; i++)
	{
		gfloat value = 0.0f;
		EqGainValueResult result;

		eq_keys(key, i);
		result = eq_store_read_gain(cfg, "xmms", key,
					    current->format ==
					    EQ_GAIN_FORMAT_ABSENT, &value);
		if (result == EQ_GAIN_VALUE_INVALID)
			g_warning("Ignoring invalid equalizer setting %s",
				  key);
		if (i < 0)
			current->preamp = value;
		else
			current->bands[i] = value;
	}
}

void config_eq_state_reset(void)
{
	G_LOCK(config_eq_state);
	memset(&state, 0, sizeof (state));
	G_UNLOCK(config_eq_state);
}

void config_eq_note_loaded(EqGainFormat format, gfloat preamp,
			   const gfloat bands[CONFIG_EQ_BANDS])
{
	G_LOCK(config_eq_state);
	memset(&state, 0, sizeof (state));
	if (format == EQ_GAIN_FORMAT_DB_V1 ||
	    format == EQ_GAIN_FORMAT_ABSENT)
	{
		state.baseline_valid = TRUE;
		state.baseline_legacy = format == EQ_GAIN_FORMAT_ABSENT;
		state.baseline_preamp = preamp;
		memcpy(state.baseline_bands, bands, sizeof (state.baseline_bands));
		if (format == EQ_GAIN_FORMAT_DB_V1)
		{
			state.own_valid = TRUE;
			state.own_preamp = preamp;
			memcpy(state.own_bands, bands, sizeof (state.own_bands));
		}
	}
	else
		state.blocked = TRUE;
	G_UNLOCK(config_eq_state);
}

gboolean config_eq_blocked(void)
{
	gboolean blocked;

	G_LOCK(config_eq_state);
	blocked = state.blocked;
	G_UNLOCK(config_eq_state);
	return blocked;
}

static void copy_state(ConfigEqSnapshot * snapshot)
{
	memset(snapshot, 0, sizeof (*snapshot));
	G_LOCK(config_eq_state);
	snapshot->baseline_valid = state.baseline_valid;
	snapshot->baseline_legacy = state.baseline_legacy;
	snapshot->baseline_preamp = state.baseline_preamp;
	memcpy(snapshot->baseline_bands, state.baseline_bands,
	       sizeof (snapshot->baseline_bands));
	snapshot->own_valid = state.own_valid;
	snapshot->own_preamp = state.own_preamp;
	memcpy(snapshot->own_bands, state.own_bands,
	       sizeof (snapshot->own_bands));
	snapshot->rejected_valid = state.rejected_valid;
	snapshot->rejected_preamp = state.rejected_preamp;
	memcpy(snapshot->rejected_bands, state.rejected_bands,
	       sizeof (snapshot->rejected_bands));
	snapshot->blocked = state.blocked;
	G_UNLOCK(config_eq_state);
}

void config_eq_snapshot_prepare(ConfigEqSnapshot * snapshot, gfloat preamp,
				const gfloat bands[CONFIG_EQ_BANDS])
{
	copy_state(snapshot);
	snapshot->enabled = !snapshot->blocked;
	snapshot->desired_preamp = preamp;
	memcpy(snapshot->desired_bands, bands, sizeof (snapshot->desired_bands));
	if (snapshot->rejected_valid &&
	    gains_equal(preamp, bands, snapshot->rejected_preamp,
			snapshot->rejected_bands))
		snapshot->unchanged = TRUE;
	else if (snapshot->own_valid)
		snapshot->unchanged = gains_equal(preamp, bands,
						  snapshot->own_preamp,
						  snapshot->own_bands);
	else
		snapshot->unchanged = !snapshot->baseline_valid ||
			gains_equal(preamp, bands, snapshot->baseline_preamp,
				    snapshot->baseline_bands);
}

void config_eq_snapshot_migration(ConfigEqSnapshot * snapshot, gfloat preamp,
				  const gfloat bands[CONFIG_EQ_BANDS])
{
	copy_state(snapshot);
	snapshot->enabled = !snapshot->blocked;
	snapshot->migration = TRUE;
	snapshot->desired_preamp = preamp;
	memcpy(snapshot->desired_bands, bands, sizeof (snapshot->desired_bands));
	snapshot->unchanged = TRUE;
}

static void set_committed(ConfigEqSnapshot * snapshot, gfloat preamp,
			  const gfloat bands[CONFIG_EQ_BANDS])
{
	snapshot->committed_valid = TRUE;
	snapshot->committed_preamp = preamp;
	memcpy(snapshot->committed_bands, bands,
	       sizeof (snapshot->committed_bands));
}

gboolean config_eq_snapshot_apply(ConfigEqSnapshot * snapshot,
				  const gchar * filename,
				  gboolean file_existed, ConfigFile * merged)
{
	CurrentGains current;
	gboolean current_is_baseline;
	gboolean current_is_own;
	gboolean current_is_desired;
	gboolean desired_is_baseline;

	g_free(snapshot->serialize_error);
	snapshot->serialize_error = NULL;
	snapshot->committed_valid = FALSE;
	snapshot->conflict = FALSE;
	snapshot->stale = FALSE;
	if (!snapshot->enabled)
		return TRUE;
	read_current(merged, &current);
	if (current.format == EQ_GAIN_FORMAT_UNKNOWN)
	{
		g_warning("Ignoring unsupported equalizer gain format '%s'",
			  current.unknown ? current.unknown : "");
		g_free(current.unknown);
		return TRUE;
	}
	if (snapshot->migration)
	{
		gboolean ok = TRUE;

		if (!file_existed)
		{
			snapshot->serialize_error = g_strdup(
				"equalizer migration target missing");
			ok = FALSE;
		}
		else if (current.format == EQ_GAIN_FORMAT_ABSENT)
		{
			gchar *error = NULL;

			if (!eq_store_ensure_backup(filename, &error))
			{
				snapshot->serialize_error = error;
				ok = FALSE;
			}
			else
			{
				write_section_gains(merged, current.preamp,
						    current.bands);
				set_committed(snapshot, current.preamp,
					      current.bands);
			}
		}
		else
		{
			snapshot->stale = TRUE;
			if (!snapshot->baseline_valid ||
			    !gains_equal(current.preamp, current.bands,
					 snapshot->baseline_preamp,
					 snapshot->baseline_bands))
			{
				snapshot->conflict = TRUE;
				g_debug("Equalizer gain conflict; keeping the "
					"saved curve");
			}
			set_committed(snapshot, current.preamp, current.bands);
		}
		g_free(current.unknown);
		return ok;
	}
	if (current.format == EQ_GAIN_FORMAT_ABSENT)
	{
		gfloat preamp = snapshot->desired_preamp;
		gfloat bands[CONFIG_EQ_BANDS];

		memcpy(bands, snapshot->desired_bands, sizeof (bands));
		if (file_existed)
		{
			gchar *error = NULL;

			if (!eq_store_ensure_backup(filename, &error))
			{
				snapshot->serialize_error = error;
				g_free(current.unknown);
				return FALSE;
			}
		}
		if (snapshot->baseline_valid && snapshot->baseline_legacy &&
		    snapshot->unchanged && file_existed)
		{
			preamp = current.preamp;
			memcpy(bands, current.bands, sizeof (bands));
		}
		write_section_gains(merged, preamp, bands);
		set_committed(snapshot, preamp, bands);
		g_free(current.unknown);
		return TRUE;
	}
	current_is_baseline = snapshot->baseline_valid &&
		gains_equal(current.preamp, current.bands,
			    snapshot->baseline_preamp,
			    snapshot->baseline_bands);
	current_is_own = snapshot->own_valid &&
		gains_equal(current.preamp, current.bands,
			    snapshot->own_preamp, snapshot->own_bands);
	current_is_desired = gains_equal(current.preamp, current.bands,
					 snapshot->desired_preamp,
					 snapshot->desired_bands);
	desired_is_baseline = snapshot->baseline_valid &&
		gains_equal(snapshot->desired_preamp, snapshot->desired_bands,
			    snapshot->baseline_preamp,
			    snapshot->baseline_bands);
	if (current_is_desired)
	{
		set_committed(snapshot, current.preamp, current.bands);
		g_free(current.unknown);
		return TRUE;
	}
	if (snapshot->baseline_valid &&
	    (snapshot->unchanged || desired_is_baseline))
	{
		set_committed(snapshot, current.preamp, current.bands);
		g_free(current.unknown);
		return TRUE;
	}
	if (!snapshot->baseline_valid || current_is_baseline ||
	    current_is_own)
	{
		write_section_gains(merged, snapshot->desired_preamp,
				    snapshot->desired_bands);
		set_committed(snapshot, snapshot->desired_preamp,
			      snapshot->desired_bands);
		g_free(current.unknown);
		return TRUE;
	}
	g_debug("Equalizer gain conflict; keeping the saved curve");
	snapshot->conflict = TRUE;
	snapshot->stale = TRUE;
	set_committed(snapshot, current.preamp, current.bands);
	g_free(current.unknown);
	return TRUE;
}

void config_eq_snapshot_complete(ConfigEqSnapshot * snapshot, gboolean ok)
{
	if (!ok || !snapshot->enabled || !snapshot->committed_valid ||
	    snapshot->blocked)
		return;
	G_LOCK(config_eq_state);
	state.baseline_valid = TRUE;
	state.baseline_legacy = FALSE;
	state.baseline_preamp = snapshot->committed_preamp;
	memcpy(state.baseline_bands, snapshot->committed_bands,
	       sizeof (state.baseline_bands));
	state.own_valid = TRUE;
	state.rejected_valid = FALSE;
	if (snapshot->conflict)
	{
		state.own_preamp = snapshot->committed_preamp;
		memcpy(state.own_bands, snapshot->committed_bands,
		       sizeof (state.own_bands));
		state.rejected_valid = TRUE;
		state.rejected_preamp = snapshot->desired_preamp;
		memcpy(state.rejected_bands, snapshot->desired_bands,
		       sizeof (state.rejected_bands));
	}
	else
	{
		state.own_preamp = snapshot->desired_preamp;
		memcpy(state.own_bands, snapshot->desired_bands,
		       sizeof (state.own_bands));
	}
	state.blocked = FALSE;
	G_UNLOCK(config_eq_state);
}

gchar *config_eq_snapshot_error_detail(ConfigEqSnapshot * snapshot)
{
	return g_strdup(snapshot->serialize_error);
}

void config_eq_snapshot_clear(ConfigEqSnapshot * snapshot)
{
	g_free(snapshot->serialize_error);
	snapshot->serialize_error = NULL;
}
