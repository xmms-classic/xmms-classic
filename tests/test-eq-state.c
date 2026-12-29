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

#include <locale.h>
#include <math.h>
#include <string.h>

#include <glib/gstdio.h>

#include "../xmms/xmms.h"
#include "../xmms/eq_gain.h"
#include "../xmms/eq_state.h"
#include "../xmms/eq_store_format.h"
#include "../libxmms/configfile.h"

Config cfg;

static gint eq_calls;
static gint eq_on;
static gfloat eq_preamp;
static gfloat eq_bands[EQ_STATE_BANDS];

gboolean input_set_eq_db(int on, float preamp, const float *bands)
{
	gint i;

	eq_calls++;
	eq_on = on;
	eq_preamp = preamp;
	for (i = 0; i < EQ_STATE_BANDS; i++)
		eq_bands[i] = bands[i];
	return TRUE;
}

static void reset_state(void)
{
	gint i;

	memset(&cfg, 0, sizeof (cfg));
	eq_calls = 0;
	eq_on = -1;
	eq_preamp = 0.0f;
	for (i = 0; i < EQ_STATE_BANDS; i++)
		eq_bands[i] = 0.0f;
}

static void test_conversion_contract(void)
{
	static const double legacy[] = {
		-20.0, -10.0, -4.8, 0.0, 1.6, 7.2, 10.0, 20.0
	};
	const double factor = 20.0 * log10(2.0) / 10.0;
	gfloat db, out;
	guint i;

	g_assert_cmpfloat_with_epsilon(EQ_GAIN_DB_PER_LEGACY, factor, 1e-12);
	for (i = 0; i < G_N_ELEMENTS(legacy); i++)
	{
		double expected = legacy[i] * factor;
		double unclamped = eq_gain_legacy_to_db_unclamped(legacy[i]);

		g_assert_true(fabs(unclamped - expected) <= 0.0001);
		g_assert_true(eq_gain_legacy_to_db(legacy[i], &db));
		if (expected < EQ_GAIN_DB_MIN)
			expected = EQ_GAIN_DB_MIN;
		else if (expected > EQ_GAIN_DB_MAX)
			expected = EQ_GAIN_DB_MAX;
		g_assert_true(fabs(db - expected) <= 0.0001);
	}
	g_assert_true(eq_gain_legacy_to_db(0.0, &db));
	g_assert_cmpfloat(db, ==, 0.0f);
	g_assert_false(eq_gain_legacy_to_db(NAN, &db));
	g_assert_false(eq_gain_legacy_to_db(INFINITY, &db));
	g_assert_false(eq_gain_legacy_to_db(-INFINITY, &db));

	g_assert_true(eq_gain_legacy_to_db(20.0, &db));
	g_assert_cmpfloat(db, ==, 12.0f);
	g_assert_true(eq_gain_db_to_legacy(db, &out));
	g_assert_true(fabs(out - 19.9316) <= 0.0001);
	g_assert_false(eq_gain_db_to_legacy(NAN, &out));
	g_assert_false(eq_gain_clamp_db(INFINITY, &db));

	g_assert_true(eq_gain_clamp_db(-100.0, &db));
	g_assert_cmpfloat(db, ==, -12.0f);
	g_assert_true(eq_gain_clamp_db(100.0, &db));
	g_assert_cmpfloat(db, ==, 12.0f);
	g_assert_true(eq_gain_clamp_db(0.125, &db));
	g_assert_cmpfloat(db, ==, 0.125f);
}

static void test_set_band_commits_config_and_playback(void)
{
	const gfloat db = 3.215f;

	reset_state();
	cfg.equalizer_active = TRUE;

	equalizerwin_set_band(4, db);

	g_assert_cmpfloat(cfg.equalizer_bands[4], ==, db);
	g_assert_cmpint(eq_calls, ==, 1);
	g_assert_cmpint(eq_on, ==, TRUE);
	g_assert_cmpfloat(eq_preamp, ==, 0.0f);
	g_assert_cmpfloat(eq_bands[4], ==, db);
}

static void test_set_band_clamps_and_preserves_precision(void)
{
	const gfloat db = (gfloat) EQ_GAIN_DB_PER_LEGACY;

	reset_state();

	equalizerwin_set_band(0, 80.0f);
	g_assert_cmpfloat(cfg.equalizer_bands[0], ==, 12.0f);

	equalizerwin_set_band(1, -80.0f);
	g_assert_cmpfloat(cfg.equalizer_bands[1], ==, -12.0f);

	equalizerwin_set_band(2, 0.05f);
	g_assert_cmpfloat(cfg.equalizer_bands[2], ==, 0.05f);

	equalizerwin_set_band(3, -0.05f);
	g_assert_cmpfloat(cfg.equalizer_bands[3], ==, -0.05f);

	equalizerwin_set_band(4, db);
	g_assert_cmpfloat(cfg.equalizer_bands[4], ==, db);

	g_assert_cmpint(eq_calls, ==, 5);
	equalizerwin_set_band(0, NAN);
	equalizerwin_set_band(0, INFINITY);
	equalizerwin_set_band(0, -INFINITY);
	g_assert_cmpfloat(cfg.equalizer_bands[0], ==, 12.0f);
	g_assert_cmpint(eq_calls, ==, 5);
}

static void test_set_preamp_commits_config_and_playback(void)
{
	gint i;

	reset_state();
	cfg.equalizer_active = TRUE;
	for (i = 0; i < EQ_STATE_BANDS; i++)
		cfg.equalizer_bands[i] = i - 5.0f;

	equalizerwin_set_preamp(-6.4f);

	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, -6.4f, 1e-5);
	g_assert_cmpint(eq_calls, ==, 1);
	g_assert_cmpint(eq_on, ==, TRUE);
	g_assert_cmpfloat_with_epsilon(eq_preamp, -6.4f, 1e-5);
	for (i = 0; i < EQ_STATE_BANDS; i++)
		g_assert_cmpfloat_with_epsilon(eq_bands[i], i - 5.0f, 1e-5);
}

static void test_set_values_commits_once(void)
{
	const gfloat wanted[EQ_STATE_BANDS] = {
		12.0f, 11.25f, 4.0f, 0.0f, -4.0f,
		-8.0f, -12.0f, 12.0f, -12.0f, 1.6f
	};
	const gfloat bands[EQ_STATE_BANDS] = {
		12.0f, 11.25f, 4.0f, 0.0f, -4.0f,
		-8.0f, -12.0f, 80.0f, -80.0f, 1.6f
	};
	gfloat got_preamp, got_bands[EQ_STATE_BANDS];
	gint i;

	reset_state();
	cfg.equalizer_active = TRUE;

	equalizerwin_set_values(8.0f, bands);

	g_assert_cmpint(eq_calls, ==, 1);
	g_assert_cmpfloat(cfg.equalizer_preamp, ==, 8.0f);
	g_assert_cmpfloat(eq_preamp, ==, 8.0f);
	for (i = 0; i < EQ_STATE_BANDS; i++)
	{
		g_assert_cmpfloat(cfg.equalizer_bands[i], ==, wanted[i]);
		g_assert_cmpfloat(eq_bands[i], ==, wanted[i]);
	}
	equalizerwin_get_values(&got_preamp, got_bands);
	g_assert_cmpfloat(got_preamp, ==, cfg.equalizer_preamp);
	for (i = 0; i < EQ_STATE_BANDS; i++)
		g_assert_cmpfloat(got_bands[i], ==, cfg.equalizer_bands[i]);
}

static void test_rejects_non_finite(void)
{
	const gfloat bands[EQ_STATE_BANDS] = {
		1.0f, -1.0f, 2.0f, -2.0f, 3.0f,
		-3.0f, 4.0f, -4.0f, 5.0f, -5.0f
	};
	const gfloat bad_bands[EQ_STATE_BANDS] = {
		7.0f, -7.0f, 2.0f, -2.0f, 3.0f,
		NAN, -3.0f, 4.0f, -4.0f, 5.0f
	};
	gfloat saved_bands[EQ_STATE_BANDS];
	gfloat saved_preamp = 0.0f;
	gint i;

	reset_state();
	cfg.equalizer_active = TRUE;
	equalizerwin_set_values(2.0f, bands);
	saved_preamp = cfg.equalizer_preamp;
	for (i = 0; i < EQ_STATE_BANDS; i++)
		saved_bands[i] = cfg.equalizer_bands[i];

	equalizerwin_set_values(NAN, bands);
	equalizerwin_set_values(2.0f, bad_bands);
	equalizerwin_set_preamp(INFINITY);
	equalizerwin_set_band(0, -INFINITY);

	g_assert_cmpint(eq_calls, ==, 1);
	g_assert_cmpfloat(cfg.equalizer_preamp, ==, saved_preamp);
	for (i = 0; i < EQ_STATE_BANDS; i++)
		g_assert_cmpfloat(cfg.equalizer_bands[i], ==, saved_bands[i]);
}

static void test_entry_points_agree(void)
{
	gfloat preamp, bands[EQ_STATE_BANDS];

	reset_state();
	cfg.equalizer_active = TRUE;
	equalizerwin_set_preamp(1.25f);
	equalizerwin_set_band(3, -2.5f);
	equalizerwin_set_band(9, 12.0f);

	g_assert_cmpfloat(equalizerwin_get_preamp(), ==, 1.25f);
	g_assert_cmpfloat(equalizerwin_get_band(3), ==, -2.5f);
	g_assert_cmpfloat(equalizerwin_get_band(9), ==, 12.0f);
	equalizerwin_get_values(&preamp, bands);
	g_assert_cmpfloat(preamp, ==, cfg.equalizer_preamp);
	g_assert_cmpfloat(bands[0], ==, cfg.equalizer_bands[0]);
	g_assert_cmpfloat(bands[3], ==, -2.5f);
	g_assert_cmpfloat(bands[9], ==, 12.0f);
	g_assert_cmpint(eq_calls, ==, 3);
}

static void test_set_active_commits_config_and_playback(void)
{
	reset_state();
	cfg.equalizer_preamp = 2.4f;
	cfg.equalizer_bands[0] = -3.2f;

	equalizerwin_set_active(TRUE);

	g_assert_cmpint(cfg.equalizer_active, ==, TRUE);
	g_assert_cmpint(eq_calls, ==, 1);
	g_assert_cmpint(eq_on, ==, TRUE);
	g_assert_cmpfloat(eq_preamp, ==, 2.4f);
	g_assert_cmpfloat(eq_bands[0], ==, -3.2f);
}

static void test_save_load_preserves_precision(void)
{
	static const double legacy[] = {
		20.0, -20.0, 10.0, 4.8, -3.2, 1.6
	};
	GError *error = NULL;
	gchar *dir = g_dir_make_tmp("xmms-eq-state-XXXXXX", &error);
	gchar *path, key[16];
	ConfigFile *out, *in;
	gfloat values[G_N_ELEMENTS(legacy)], read;
	guint i;

	g_assert_no_error(error);
	g_assert_nonnull(dir);
	out = xmms_cfg_new();
	for (i = 0; i < G_N_ELEMENTS(legacy); i++)
	{
		g_assert_true(eq_gain_legacy_to_db(legacy[i], &values[i]));
		g_snprintf(key, sizeof (key), "gain%u", i);
		eq_store_write_gain(out, "equalizer", key, values[i]);
	}
	path = g_build_filename(dir, "config", NULL);
	g_assert_true(xmms_cfg_write_file(out, path));
	xmms_cfg_free(out);
	in = xmms_cfg_open_file(path);
	g_assert_nonnull(in);
	for (i = 0; i < G_N_ELEMENTS(legacy); i++)
	{
		g_snprintf(key, sizeof (key), "gain%u", i);
		g_assert_true(xmms_cfg_read_float(in, "equalizer", key,
						  &read));
		g_assert_cmpfloat(read, ==, values[i]);
	}
	xmms_cfg_free(in);
	g_remove(path);
	g_rmdir(dir);
	g_free(path);
	g_free(dir);
}

static void test_position_mapping_roundtrips(void)
{
	gint position;

	g_assert_cmpint(eq_position_clamp(-1), ==, 0);
	g_assert_cmpint(eq_position_clamp(51), ==, 50);
	g_assert_cmpint(eq_position_clamp(23), ==, 23);
	g_assert_cmpint(eq_position_clamp(24), ==, 25);
	g_assert_cmpint(eq_position_clamp(25), ==, 25);
	g_assert_cmpint(eq_position_clamp(26), ==, 25);
	g_assert_cmpint(eq_position_clamp(27), ==, 27);

	g_assert_cmpfloat_with_epsilon(eq_position_to_value(0), 12.0f, 1e-5);
	g_assert_cmpfloat_with_epsilon(eq_position_to_value(25), 0.0f, 1e-5);
	g_assert_cmpfloat_with_epsilon(eq_position_to_value(50), -12.0f, 1e-5);
	g_assert_cmpfloat_with_epsilon(eq_position_to_value(1), 11.52f, 1e-5);
	g_assert_cmpint(eq_value_to_position(100.0f), ==, 0);
	g_assert_cmpint(eq_value_to_position(-100.0f), ==, 50);
	g_assert_cmpint(eq_value_to_position(0.73f), ==, 23);
	g_assert_cmpint(eq_value_to_position(-0.73f), ==, 27);
	g_assert_cmpint(eq_value_to_position(0.24f), ==, 25);
	g_assert_cmpint(eq_value_to_position(0.48f), ==, 25);

	for (position = 0; position <= 50; position++)
	{
		gfloat value = eq_position_to_value(position);
		gint expected = position;

		if (position >= 24 && position <= 26)
			expected = 25;
		g_assert_cmpint(eq_value_to_position(value), ==, expected);
	}
}

static void test_gain_write_locale_independent(void)
{
	static const gchar *const locales[] = {
		"de_DE.UTF-8", "fr_FR.UTF-8", "de_DE", "fr_FR"
	};
	ConfigFile *cfg = xmms_cfg_new();
	gchar *saved = g_strdup(setlocale(LC_NUMERIC, NULL));
	gchar *value = NULL;
	gboolean found = FALSE;
	guint i;

	for (i = 0; i < G_N_ELEMENTS(locales); i++)
		if (setlocale(LC_NUMERIC, locales[i]))
		{
			found = TRUE;
			break;
		}
	if (found)
	{
		eq_store_write_gain(cfg, "equalizer", "gain", 3.5f);
		g_assert_true(xmms_cfg_read_string(cfg, "equalizer", "gain",
						   &value));
		g_assert_cmpstr(value, ==, "3.5");
		g_free(value);
	}
	else
		g_test_message("no decimal-comma locale installed");
	setlocale(LC_NUMERIC, saved);
	g_free(saved);
	xmms_cfg_free(cfg);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/eq-state/conversion-contract",
			test_conversion_contract);
	g_test_add_func("/eq-state/entry-points-agree",
			test_entry_points_agree);
	g_test_add_func("/eq-state/position-mapping-roundtrips",
			test_position_mapping_roundtrips);
	g_test_add_func("/eq-state/rejects-non-finite",
			test_rejects_non_finite);
	g_test_add_func("/eq-state/save-load-preserves-precision",
			test_save_load_preserves_precision);
	g_test_add_func("/eq-state/set-active-commits",
			test_set_active_commits_config_and_playback);
	g_test_add_func("/eq-state/set-band-clamps-and-preserves-precision",
			test_set_band_clamps_and_preserves_precision);
	g_test_add_func("/eq-state/set-band-commits",
			test_set_band_commits_config_and_playback);
	g_test_add_func("/eq-state/set-preamp-commits",
			test_set_preamp_commits_config_and_playback);
	g_test_add_func("/eq-state/set-values-commits-once",
			test_set_values_commits_once);
	g_test_add_func("/eq-state/gain-write-locale-independent",
			test_gain_write_locale_independent);

	return g_test_run();
}
