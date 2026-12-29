#include <string.h>

#include "xmms/input_eq_db.h"

enum
{
	FIXTURE_EQ_VALID,
	FIXTURE_EQ_BAD_MAGIC,
	FIXTURE_EQ_BAD_VERSION,
	FIXTURE_EQ_BAD_SIZE,
	FIXTURE_EQ_BAD_PLUGIN,
	FIXTURE_EQ_NULL_SETTER,
	FIXTURE_EQ_BAD_BAND_COUNT,
	FIXTURE_EQ_NULL_BAND_HZ,
	FIXTURE_EQ_BAD_BAND_HZ,
	FIXTURE_EQ_BAND_HZ_FAILS,
	FIXTURE_EQ_NULL_EXTENSION,
	FIXTURE_EQ_SETTER_REJECT,
};

static InputPlugin plugin;
#ifndef FIXTURE_EQ_LEGACY_ONLY
static const double band_hz[XMMS_INPUT_EQ_DB_BANDS] = {
	31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
};
#endif
static gint legacy_calls;
static gint native_calls;
static gint legacy_on;
static gint native_on;
static gfloat legacy_preamp;
static gfloat native_preamp;
static gfloat legacy_bands[XMMS_INPUT_EQ_DB_BANDS];
static gfloat native_bands[XMMS_INPUT_EQ_DB_BANDS];

static void legacy_set_eq(int on, float preamp, float *bands)
{
	legacy_calls++;
	legacy_on = on;
	legacy_preamp = preamp;
	if (bands)
		memcpy(legacy_bands, bands, sizeof legacy_bands);
}

#ifndef FIXTURE_EQ_LEGACY_ONLY
static InputPlugin other_plugin;
static const double bad_band_hz[XMMS_INPUT_EQ_DB_BANDS] = {
	31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 0.0
};
static gint mode;

static gboolean native_set_eq(int on, gfloat preamp, const gfloat *bands)
{
	native_calls++;
	native_on = on;
	native_preamp = preamp;
	memcpy(native_bands, bands, sizeof native_bands);
	return mode != FIXTURE_EQ_SETTER_REJECT;
}

static gboolean good_band_hz(double *out)
{
	guint i;

	for (i = 0; i < XMMS_INPUT_EQ_DB_BANDS; i++)
		out[i] = band_hz[i];
	return TRUE;
}

static gboolean bad_band_hz_get(double *out)
{
	guint i;

	for (i = 0; i < XMMS_INPUT_EQ_DB_BANDS; i++)
		out[i] = bad_band_hz[i];
	return TRUE;
}

static gboolean failing_band_hz(double *out)
{
	(void) out;
	return FALSE;
}
#endif

void fixture_eq_reset(void)
{
	legacy_calls = 0;
	native_calls = 0;
	legacy_on = 0;
	native_on = 0;
	legacy_preamp = 0.0f;
	native_preamp = 0.0f;
	memset(legacy_bands, 0, sizeof legacy_bands);
	memset(native_bands, 0, sizeof native_bands);
}

#ifndef FIXTURE_EQ_LEGACY_ONLY
void fixture_eq_set_mode(int value)
{
	mode = value;
}
#else
void fixture_eq_set_mode(int value)
{
	(void) value;
}
#endif

gint fixture_eq_legacy_calls(void) { return legacy_calls; }
gint fixture_eq_native_calls(void) { return native_calls; }
gint fixture_eq_legacy_on(void) { return legacy_on; }
gint fixture_eq_native_on(void) { return native_on; }
gfloat fixture_eq_legacy_preamp(void) { return legacy_preamp; }
gfloat fixture_eq_native_preamp(void) { return native_preamp; }
const gfloat *fixture_eq_legacy_bands(void) { return legacy_bands; }
const gfloat *fixture_eq_native_bands(void) { return native_bands; }

#ifndef FIXTURE_EQ_LEGACY_ONLY
const XmmsInputEqDbV1 *get_iplugin_eq_db_v1(InputPlugin *descriptor)
{
	static XmmsInputEqDbV1 extension;

	if (mode == FIXTURE_EQ_NULL_EXTENSION)
		return NULL;
	extension = (XmmsInputEqDbV1) {
		.magic = XMMS_INPUT_EQ_DB_V1_MAGIC,
		.version = XMMS_INPUT_EQ_DB_V1_VERSION,
		.struct_size = sizeof (XmmsInputEqDbV1),
		.plugin = descriptor,
		.set_eq_db = native_set_eq,
		.get_band_hz = good_band_hz,
		.band_count = XMMS_INPUT_EQ_DB_BANDS,
	};
	switch (mode)
	{
	case FIXTURE_EQ_BAD_MAGIC:
		extension.magic++;
		break;
	case FIXTURE_EQ_BAD_VERSION:
		extension.version++;
		break;
	case FIXTURE_EQ_BAD_SIZE:
		extension.struct_size--;
		break;
	case FIXTURE_EQ_BAD_PLUGIN:
		extension.plugin = &other_plugin;
		break;
	case FIXTURE_EQ_NULL_SETTER:
		extension.set_eq_db = NULL;
		break;
	case FIXTURE_EQ_BAD_BAND_COUNT:
		extension.band_count--;
		break;
	case FIXTURE_EQ_NULL_BAND_HZ:
		extension.get_band_hz = NULL;
		break;
	case FIXTURE_EQ_BAD_BAND_HZ:
		extension.get_band_hz = bad_band_hz_get;
		break;
	case FIXTURE_EQ_BAND_HZ_FAILS:
		extension.get_band_hz = failing_band_hz;
		break;
	default:
		break;
	}
	return &extension;
}
#endif

InputPlugin *get_iplugin_info(void)
{
	plugin.description = "fixture eq input";
	plugin.set_eq = legacy_set_eq;
	return &plugin;
}
