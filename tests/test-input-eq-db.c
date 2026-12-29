#include <math.h>
#include <stddef.h>
#include <string.h>

#include <gmodule.h>

#include "xmms/eq_gain.h"
#include "xmms/input_eq_db.h"
#include "xmms/util_dialog.h"
#include "xmms/widget.h"

void widget_connect_key(GtkWidget *widget, WidgetEventReturnCb cb,
			gpointer data)
{
	(void) widget;
	(void) cb;
	(void) data;
}

gboolean util_dialog_keypress_cb(GtkWidget *widget, WidgetEvent *event,
				 gpointer data)
{
	(void) widget;
	(void) event;
	(void) data;
	return FALSE;
}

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

typedef struct
{
	GModule *module;
	InputPlugin *plugin;
} LoadedPlugin;

static gpointer fixture_symbol(LoadedPlugin *loaded, const char *name)
{
	gpointer symbol = NULL;

	g_assert_true(g_module_symbol(loaded->module, name, &symbol));
	g_assert_nonnull(symbol);
	return symbol;
}

static LoadedPlugin load_plugin(const char *path)
{
	LoadedPlugin loaded = { 0 };
	InputPlugin *(*get_info)(void);
	gpointer symbol = NULL;

	g_assert_nonnull(path);
	g_assert_cmpstr(path, !=, "");
	loaded.module = g_module_open(path, G_MODULE_BIND_LOCAL);
	g_assert_nonnull(loaded.module);
	g_assert_true(g_module_symbol(loaded.module, "get_iplugin_info",
				      &symbol));
	g_assert_nonnull(symbol);
	get_info = (InputPlugin *(*)(void)) symbol;
	loaded.plugin = get_info();
	g_assert_nonnull(loaded.plugin);
	loaded.plugin->handle = loaded.module;
	return loaded;
}

static void close_plugin(LoadedPlugin *loaded)
{
	if (!loaded->module)
		return;
	loaded->plugin->handle = NULL;
	g_module_close(loaded->module);
	loaded->module = NULL;
	loaded->plugin = NULL;
}

static void fixture_reset(LoadedPlugin *loaded)
{
	void (*reset)(void) = fixture_symbol(loaded, "fixture_eq_reset");

	reset();
}

static void fixture_set_mode(LoadedPlugin *loaded, int mode)
{
	void (*set_mode)(int) =
		fixture_symbol(loaded, "fixture_eq_set_mode");

	set_mode(mode);
}

static gint fixture_call_count(LoadedPlugin *loaded, const char *name)
{
	gint (*count)(void) = fixture_symbol(loaded, name);

	return count();
}

static gfloat fixture_float(LoadedPlugin *loaded, const char *name)
{
	gfloat (*value)(void) = fixture_symbol(loaded, name);

	return value();
}

static void fixture_bands(LoadedPlugin *loaded, const char *name, gfloat *out)
{
	const gfloat *(*bands)(void) = fixture_symbol(loaded, name);

	memcpy(out, bands(), XMMS_INPUT_EQ_DB_BANDS * sizeof (gfloat));
}

static gfloat legacy_of(gfloat db)
{
	gfloat legacy = 0.0f;

	g_assert_true(eq_gain_db_to_legacy(db, &legacy));
	return legacy;
}

static void test_installed_layout(void)
{
	g_assert_cmpuint(sizeof (InputPlugin), ==, 24 * sizeof (void *));
	g_assert_cmpuint(offsetof(InputPlugin, handle), ==, 0);
	g_assert_cmpuint(offsetof(InputPlugin, set_eq),
			 ==, 12 * sizeof (void *));
	g_assert_cmpuint(offsetof(InputPlugin, output),
			 ==, 23 * sizeof (void *));
}

static void test_native_host(void)
{
	LoadedPlugin loaded = load_plugin(FIXTURE_EQ_MODULE);
	const XmmsInputEqDbV1 *ext;
	const gfloat native_bands[XMMS_INPUT_EQ_DB_BANDS] = {
		-40.0f, -12.0f, -6.0f, 0.0f, 3.5f,
		6.0f, 12.0f, 40.0f, 1.0f, -1.0f
	};
	gfloat recorded[XMMS_INPUT_EQ_DB_BANDS];
	gfloat invalid[XMMS_INPUT_EQ_DB_BANDS];
	double hz[XMMS_INPUT_EQ_DB_BANDS];
	guint i;

	fixture_reset(&loaded);
	ext = input_eq_db_lookup(loaded.plugin);
	g_assert_nonnull(ext);
	g_assert_cmpuint(ext->magic, ==, XMMS_INPUT_EQ_DB_V1_MAGIC);
	g_assert_cmpuint(ext->version, ==, XMMS_INPUT_EQ_DB_V1_VERSION);
	g_assert_cmpuint(ext->struct_size, ==, sizeof (XmmsInputEqDbV1));
	g_assert_true(ext->plugin == loaded.plugin);
	g_assert_nonnull(ext->set_eq_db);
	g_assert_cmpuint(ext->band_count, ==, XMMS_INPUT_EQ_DB_BANDS);
	g_assert_nonnull(ext->get_band_hz);
	g_assert_true(input_eq_db_band_hz(ext, hz));
	for (i = 0; i < ext->band_count; i++)
		g_assert_cmpfloat(hz[i], >, 0.0);

	g_assert_true(input_plugin_set_eq_db(loaded.plugin, TRUE, 30.0f,
					     native_bands));
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_native_calls"), ==, 1);
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_legacy_calls"), ==, 0);
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_native_on"), ==, 1);
	g_assert_cmpfloat(fixture_float(&loaded,
					"fixture_eq_native_preamp"), ==, 12.0f);
	fixture_bands(&loaded, "fixture_eq_native_bands", recorded);
	g_assert_cmpfloat(recorded[0], ==, -12.0f);
	g_assert_cmpfloat(recorded[1], ==, -12.0f);
	g_assert_cmpfloat(recorded[2], ==, -6.0f);
	g_assert_cmpfloat(recorded[4], ==, 3.5f);
	g_assert_cmpfloat(recorded[6], ==, 12.0f);
	g_assert_cmpfloat(recorded[7], ==, 12.0f);

	fixture_reset(&loaded);
	memcpy(invalid, native_bands, sizeof invalid);
	invalid[5] = NAN;
	g_assert_false(input_plugin_set_eq_db(loaded.plugin, TRUE, 0.0f,
					      invalid));
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_native_calls"), ==, 0);
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_legacy_calls"), ==, 0);
	g_assert_false(input_plugin_set_eq_db(loaded.plugin, TRUE, INFINITY,
					      native_bands));
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_native_calls"), ==, 0);
	g_assert_false(input_plugin_set_eq_db(loaded.plugin, TRUE, 0.0f,
					      NULL));
	close_plugin(&loaded);
}

static void test_old_host_legacy_callback(void)
{
	LoadedPlugin loaded = load_plugin(FIXTURE_EQ_MODULE);
	const gfloat legacy_bands[XMMS_INPUT_EQ_DB_BANDS] = {
		1.0f, -2.0f, 3.0f, -4.0f, 5.0f,
		-6.0f, 7.0f, -8.0f, 9.0f, -10.0f
	};
	gfloat recorded[XMMS_INPUT_EQ_DB_BANDS];

	fixture_reset(&loaded);
	g_assert_nonnull(loaded.plugin->set_eq);
	loaded.plugin->set_eq(TRUE, 4.5f, (float *) legacy_bands);
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_legacy_calls"), ==, 1);
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_native_calls"), ==, 0);
	g_assert_cmpfloat(fixture_float(&loaded,
					"fixture_eq_legacy_preamp"), ==, 4.5f);
	fixture_bands(&loaded, "fixture_eq_legacy_bands", recorded);
	g_assert_cmpmem(recorded, sizeof recorded, legacy_bands,
			sizeof legacy_bands);
	close_plugin(&loaded);
}

static void test_new_host_with_legacy_module(void)
{
	LoadedPlugin loaded = load_plugin(FIXTURE_EQ_LEGACY_MODULE);
	const gfloat bands[XMMS_INPUT_EQ_DB_BANDS] = {
		-40.0f, -12.0f, -6.0f, 0.0f, 3.0f,
		6.0f, 12.0f, 40.0f, 1.0f, -1.0f
	};
	gfloat recorded[XMMS_INPUT_EQ_DB_BANDS];
	guint i;

	g_assert_null(input_eq_db_lookup(loaded.plugin));
	fixture_reset(&loaded);
	g_assert_true(input_plugin_set_eq_db(loaded.plugin, TRUE, 30.0f,
					     bands));
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_legacy_calls"), ==, 1);
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_native_calls"), ==, 0);
	g_assert_cmpfloat_with_epsilon(
		fixture_float(&loaded, "fixture_eq_legacy_preamp"),
		legacy_of(12.0f), 1e-5);
	fixture_bands(&loaded, "fixture_eq_legacy_bands", recorded);
	for (i = 0; i < XMMS_INPUT_EQ_DB_BANDS; i++)
	{
		gfloat db = bands[i];

		if (db < EQ_GAIN_DB_MIN)
			db = EQ_GAIN_DB_MIN;
		else if (db > EQ_GAIN_DB_MAX)
			db = EQ_GAIN_DB_MAX;
		g_assert_cmpfloat_with_epsilon(recorded[i], legacy_of(db),
					       1e-5);
	}
	close_plugin(&loaded);
}

static void test_mismatched_extension_falls_back(void)
{
	LoadedPlugin loaded = load_plugin(FIXTURE_EQ_MODULE);
	const gfloat bands[XMMS_INPUT_EQ_DB_BANDS] = { 0 };
	int mode;

	for (mode = FIXTURE_EQ_BAD_MAGIC;
	     mode <= FIXTURE_EQ_NULL_EXTENSION; mode++)
	{
		fixture_reset(&loaded);
		fixture_set_mode(&loaded, mode);
		g_assert_null(input_eq_db_lookup(loaded.plugin));
		g_assert_true(input_plugin_set_eq_db(loaded.plugin, TRUE, 1.5f,
						     bands));
		g_assert_cmpint(fixture_call_count(
					&loaded, "fixture_eq_legacy_calls"),
				==, 1);
		g_assert_cmpint(fixture_call_count(
					&loaded, "fixture_eq_native_calls"),
				==, 0);
		g_assert_cmpfloat_with_epsilon(
			fixture_float(&loaded,
				      "fixture_eq_legacy_preamp"),
			legacy_of(1.5f), 1e-5);
	}
	fixture_reset(&loaded);
	fixture_set_mode(&loaded, FIXTURE_EQ_VALID);
	g_assert_nonnull(input_eq_db_lookup(loaded.plugin));
	close_plugin(&loaded);
}

static void test_native_setter_rejection(void)
{
	LoadedPlugin loaded = load_plugin(FIXTURE_EQ_MODULE);
	const gfloat bands[XMMS_INPUT_EQ_DB_BANDS] = { 0 };

	fixture_reset(&loaded);
	fixture_set_mode(&loaded, FIXTURE_EQ_SETTER_REJECT);
	g_assert_nonnull(input_eq_db_lookup(loaded.plugin));
	g_assert_false(input_plugin_set_eq_db(loaded.plugin, TRUE, 1.5f,
					      bands));
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_native_calls"), ==, 1);
	g_assert_cmpint(fixture_call_count(&loaded,
					   "fixture_eq_legacy_calls"), ==, 0);
	fixture_reset(&loaded);
	fixture_set_mode(&loaded, FIXTURE_EQ_VALID);
	close_plugin(&loaded);
}

static void test_bundled_mpg123_extension(void)
{
	LoadedPlugin loaded = load_plugin(MPG123_MODULE);
	const XmmsInputEqDbV1 *ext = input_eq_db_lookup(loaded.plugin);
	double hz[XMMS_INPUT_EQ_DB_BANDS];
	gfloat zeros[XMMS_INPUT_EQ_DB_BANDS] = { 0 };
	gfloat invalid[XMMS_INPUT_EQ_DB_BANDS] = { 0 };
	guint i;

	g_assert_nonnull(ext);
	g_assert_cmpuint(ext->magic, ==, XMMS_INPUT_EQ_DB_V1_MAGIC);
	g_assert_cmpuint(ext->version, ==, XMMS_INPUT_EQ_DB_V1_VERSION);
	g_assert_cmpuint(ext->struct_size, ==, sizeof (XmmsInputEqDbV1));
	g_assert_true(ext->plugin == loaded.plugin);
	g_assert_nonnull(ext->set_eq_db);
	g_assert_nonnull(ext->get_band_hz);
	g_assert_nonnull(loaded.plugin->set_eq);
	g_assert_cmpuint(ext->band_count, ==, XMMS_INPUT_EQ_DB_BANDS);
	g_assert_true(input_eq_db_band_hz(ext, hz));
	for (i = 0; i < ext->band_count; i++)
	{
		g_assert_true(isfinite(hz[i]));
		g_assert_cmpfloat(hz[i], >, 0.0);
		if (i > 0)
			g_assert_cmpfloat(hz[i], >, hz[i - 1]);
	}
	invalid[3] = NAN;
	g_assert_false(ext->set_eq_db(TRUE, NAN, zeros));
	g_assert_false(ext->set_eq_db(TRUE, 0.0f, invalid));
	close_plugin(&loaded);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/input-eq-db/installed-layout",
			test_installed_layout);
	g_test_add_func("/input-eq-db/native-host", test_native_host);
	g_test_add_func("/input-eq-db/old-host-legacy-callback",
			test_old_host_legacy_callback);
	g_test_add_func("/input-eq-db/new-host-legacy-module",
			test_new_host_with_legacy_module);
	g_test_add_func("/input-eq-db/mismatch-fallback",
			test_mismatched_extension_falls_back);
	g_test_add_func("/input-eq-db/native-setter-reject",
			test_native_setter_rejection);
	g_test_add_func("/input-eq-db/bundled-mpg123",
			test_bundled_mpg123_extension);
	return g_test_run();
}
