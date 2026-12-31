#include <dlfcn.h>
#include <math.h>
#include <string.h>
#include "bench-input-eq.h"

static const XmmsInputEqDbV1 *lookup_extension(InputPlugin *plugin,
					       const char *module_path)
{
	void *handle;
	XmmsGetInputEqDbV1Func get_extension;
	const XmmsInputEqDbV1 *ext;

	if (!plugin || !module_path)
		return NULL;
	handle = dlopen(module_path, RTLD_NOW | RTLD_NOLOAD);
	if (!handle)
		return NULL;
	get_extension = (XmmsGetInputEqDbV1Func) dlsym(handle,
						       "get_iplugin_eq_db_v1");
	if (!get_extension)
	{
		dlclose(handle);
		return NULL;
	}
	ext = get_extension(plugin);
	if (!ext || ext->magic != XMMS_INPUT_EQ_DB_V1_MAGIC ||
	    ext->version != XMMS_INPUT_EQ_DB_V1_VERSION ||
	    ext->struct_size != sizeof (*ext) || ext->plugin != plugin ||
	    !ext->set_eq_db || ext->band_count != BENCH_EQ_BANDS ||
	    !ext->get_band_hz)
		ext = NULL;
	dlclose(handle);
	return ext;
}

void bench_info_text(char *text)
{
	(void) text;
}

void bench_eq_init(BenchEq *eq)
{
	static const double legacy_bands[BENCH_EQ_BANDS] =
		{ 6, 4, 2, 0, -2, -2, 0, 2, 4, 6 };

	memset(eq, 0, sizeof (*eq));
	g_strlcpy(eq->interface, "legacy", sizeof (eq->interface));
	g_strlcpy(eq->curve, "benchmark", sizeof (eq->curve));
	g_strlcpy(eq->units, "legacy_units", sizeof (eq->units));
	memcpy(eq->bands, legacy_bands, sizeof (eq->bands));
}

static gboolean parse_bands(BenchEq *eq, const char *text)
{
	gchar **parts = g_strsplit(text, ",", -1);
	guint n = g_strv_length(parts);
	gboolean ok = n == BENCH_EQ_BANDS;

	for (guint i = 0; ok && i < n; i++)
	{
		gchar *end = NULL;
		double value = g_ascii_strtod(parts[i], &end);

		if (end == parts[i] || *end || !isfinite(value))
			ok = FALSE;
		else
			eq->bands[i] = value;
	}
	if (!ok)
		g_error("--eq-bands expects %d comma-separated finite numbers",
			BENCH_EQ_BANDS);
	g_strfreev(parts);
	return ok;
}

gboolean bench_eq_option(BenchEq *eq, int argc, char **argv, int *index)
{
	const char *arg = argv[*index];

	if (!strcmp(arg, "--eq"))
	{
		eq->enabled = TRUE;
		return TRUE;
	}
	if (!strcmp(arg, "--eq-before-play"))
	{
		eq->before_play = TRUE;
		return TRUE;
	}
	if (!strcmp(arg, "--eq-interface") && *index + 1 < argc)
	{
		g_strlcpy(eq->interface, argv[++(*index)],
			  sizeof (eq->interface));
		if (!strcmp(eq->interface, "native"))
			g_strlcpy(eq->units, "db", sizeof (eq->units));
		else
			g_strlcpy(eq->units, "legacy_units",
				  sizeof (eq->units));
		return TRUE;
	}
	if (!strcmp(arg, "--eq-curve") && *index + 1 < argc)
	{
		g_strlcpy(eq->curve, argv[++(*index)], sizeof (eq->curve));
		return TRUE;
	}
	if (!strcmp(arg, "--eq-preamp") && *index + 1 < argc)
	{
		eq->preamp = g_ascii_strtod(argv[++(*index)], NULL);
		if (!isfinite(eq->preamp))
			g_error("--eq-preamp must be finite");
		return TRUE;
	}
	if (!strcmp(arg, "--eq-bands") && *index + 1 < argc)
		return parse_bands(eq, argv[++(*index)]);
	return FALSE;
}

static void capture_band_hz(const XmmsInputEqDbV1 *ext, BenchEq *eq)
{
	double hz[BENCH_EQ_BANDS];

	eq->band_hz_valid = FALSE;
	if (!ext || !ext->get_band_hz || !ext->get_band_hz(hz))
		return;
	for (int i = 0; i < BENCH_EQ_BANDS; i++)
		if (!isfinite(hz[i]) || hz[i] <= 0.0)
			return;
	memcpy(eq->band_hz, hz, sizeof (eq->band_hz));
	eq->band_hz_valid = TRUE;
}

gboolean bench_eq_apply(InputPlugin *plugin, const char *module_path,
			BenchEq *eq)
{
	if (!eq->enabled || eq->applied)
		return TRUE;
	eq->applied = FALSE;
	if (!strcmp(eq->interface, "native"))
	{
		const XmmsInputEqDbV1 *ext =
			lookup_extension(plugin, module_path);
		gfloat preamp = (gfloat) eq->preamp;
		gfloat bands[BENCH_EQ_BANDS];

		if (!ext)
			return FALSE;
		for (int i = 0; i < BENCH_EQ_BANDS; i++)
			bands[i] = (gfloat) eq->bands[i];
		eq->applied = ext->set_eq_db(TRUE, preamp, bands);
		capture_band_hz(ext, eq);
		return eq->applied;
	}
	if (strcmp(eq->interface, "legacy") || !plugin->set_eq)
		return FALSE;
	{
		gfloat preamp = (gfloat) eq->preamp;
		gfloat bands[BENCH_EQ_BANDS];

		for (int i = 0; i < BENCH_EQ_BANDS; i++)
			bands[i] = (gfloat) eq->bands[i];
		plugin->set_eq(TRUE, preamp, bands);
		eq->applied = TRUE;
	}
	return TRUE;
}

void bench_eq_finish(InputPlugin *plugin, const char *module_path, BenchEq *eq)
{
	const XmmsInputEqDbV1 *ext;

	if (!eq->enabled || strcmp(eq->interface, "native"))
		return;
	ext = lookup_extension(plugin, module_path);
	capture_band_hz(ext, eq);
}
