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

#include "xmms.h"

#include "eq_state.h"

static EqStateChangedFunc eq_state_changed;
static gpointer eq_state_changed_data;
static EqStateEditedFunc eq_state_edited;
static gpointer eq_state_edited_data;

void eq_state_set_changed_func(EqStateChangedFunc func, gpointer data)
{
	eq_state_changed = func;
	eq_state_changed_data = data;
}

void eq_state_set_edited_func(EqStateEditedFunc func, gpointer data)
{
	eq_state_edited = func;
	eq_state_edited_data = data;
}

gint eq_position_clamp(gint position)
{
	if (position < 0)
		return 0;
	if (position > 50)
		return 50;
	if (position >= 24 && position <= 26)
		return 25;
	return position;
}

gint eq_value_to_position(gfloat value)
{
	gint position;

	if (isnan(value))
		value = 0.0f;
	else if (value > EQ_GAIN_DB_MAX)
		value = EQ_GAIN_DB_MAX;
	else if (value < EQ_GAIN_DB_MIN)
		value = EQ_GAIN_DB_MIN;

	position = 25 - (gint) round((gdouble) value / 0.48);
	return eq_position_clamp(position);
}

gfloat eq_position_to_value(gint position)
{
	return (gfloat) (EQ_GAIN_DB_MAX - ((gdouble) position * 0.48));
}

static void eq_state_push(void)
{
	input_set_eq_db(cfg.equalizer_active, cfg.equalizer_preamp,
			cfg.equalizer_bands);
}

static void eq_state_emit(void)
{
	eq_state_push();
	if (eq_state_changed)
		eq_state_changed(eq_state_changed_data);
}

static void eq_state_notify_edited(void)
{
	if (eq_state_edited)
		eq_state_edited(eq_state_edited_data);
}

void equalizerwin_set_preamp(gfloat preamp)
{
	gfloat clamped;
	gboolean changed;

	if (!eq_gain_clamp_db(preamp, &clamped))
		return;
	changed = cfg.equalizer_preamp != clamped;
	cfg.equalizer_preamp = clamped;
	if (changed)
		eq_state_notify_edited();
	eq_state_emit();
}

void equalizerwin_set_band(gint band, gfloat value)
{
	gfloat clamped;
	gboolean changed;

	g_return_if_fail(band >= 0 && band < EQ_STATE_BANDS);
	if (!eq_gain_clamp_db(value, &clamped))
		return;
	changed = cfg.equalizer_bands[band] != clamped;
	cfg.equalizer_bands[band] = clamped;
	if (changed)
		eq_state_notify_edited();
	eq_state_emit();
}

static void eq_state_apply_values(gfloat preamp,
				  const gfloat bands[EQ_STATE_BANDS],
				  gboolean edited)
{
	gfloat clamped_preamp;
	gfloat clamped_bands[EQ_STATE_BANDS];
	gboolean changed;
	gint i;

	if (!eq_gain_clamp_db(preamp, &clamped_preamp))
		return;
	for (i = 0; i < EQ_STATE_BANDS; i++)
		if (!eq_gain_clamp_db(bands[i], &clamped_bands[i]))
			return;
	changed = cfg.equalizer_preamp != clamped_preamp;
	for (i = 0; i < EQ_STATE_BANDS; i++)
		if (cfg.equalizer_bands[i] != clamped_bands[i])
			changed = TRUE;
	cfg.equalizer_preamp = clamped_preamp;
	for (i = 0; i < EQ_STATE_BANDS; i++)
		cfg.equalizer_bands[i] = clamped_bands[i];
	if (edited && changed)
		eq_state_notify_edited();
	eq_state_emit();
}

void equalizerwin_set_values(gfloat preamp,
			     const gfloat bands[EQ_STATE_BANDS])
{
	eq_state_apply_values(preamp, bands, TRUE);
}

void equalizerwin_reconcile_values(gfloat preamp,
				   const gfloat bands[EQ_STATE_BANDS])
{
	eq_state_apply_values(preamp, bands, FALSE);
}

void equalizerwin_set_active(gboolean active)
{
	cfg.equalizer_active = active;
	eq_state_emit();
}

void equalizerwin_apply_state(void)
{
	eq_state_push();
}

gfloat equalizerwin_get_preamp(void)
{
	return cfg.equalizer_preamp;
}

gfloat equalizerwin_get_band(gint band)
{
	g_return_val_if_fail(band >= 0 && band < EQ_STATE_BANDS, 0.0f);

	return cfg.equalizer_bands[band];
}

void equalizerwin_get_values(gfloat *preamp, gfloat bands[EQ_STATE_BANDS])
{
	gint i;

	if (preamp)
		*preamp = cfg.equalizer_preamp;
	if (bands)
		for (i = 0; i < EQ_STATE_BANDS; i++)
			bands[i] = cfg.equalizer_bands[i];
}
