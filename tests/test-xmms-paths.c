#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>

#define PLUGIN_DIR "/fallback/plugins"
#define DATA_DIR "/fallback/data"
#define LOCALEDIR "/fallback/locale"

#include "libxmms/xmms_paths.h"

static void test_fallbacks(void)
{
	g_unsetenv("XMMS_PLUGIN_DIR");
	g_unsetenv("XMMS_DATA_DIR");
	g_unsetenv("XMMS_LOCALE_DIR");
	g_assert_cmpstr(XMMS_PLUGIN_DIR, ==, PLUGIN_DIR);
	g_assert_cmpstr(XMMS_DATA_DIR, ==, DATA_DIR);
	g_assert_cmpstr(XMMS_LOCALE_DIR, ==, LOCALEDIR);

	g_setenv("XMMS_PLUGIN_DIR", "", TRUE);
	g_setenv("XMMS_DATA_DIR", "", TRUE);
	g_setenv("XMMS_LOCALE_DIR", "", TRUE);
	g_assert_cmpstr(XMMS_PLUGIN_DIR, ==, PLUGIN_DIR);
	g_assert_cmpstr(XMMS_DATA_DIR, ==, DATA_DIR);
	g_assert_cmpstr(XMMS_LOCALE_DIR, ==, LOCALEDIR);
}

static void test_overrides(void)
{
	g_setenv("XMMS_PLUGIN_DIR", "/bundle/plugins", TRUE);
	g_setenv("XMMS_DATA_DIR", "/bundle/data", TRUE);
	g_setenv("XMMS_LOCALE_DIR", "/bundle/locale", TRUE);
	g_assert_cmpstr(XMMS_PLUGIN_DIR, ==, "/bundle/plugins");
	g_assert_cmpstr(XMMS_DATA_DIR, ==, "/bundle/data");
	g_assert_cmpstr(XMMS_LOCALE_DIR, ==, "/bundle/locale");
}

static void test_vis_plugin_asset_paths(void)
{
	gchar *source = g_dir_make_tmp("xmms-paths-XXXXXX", NULL);
	gchar *vis_dir = g_build_filename(source, "vis", NULL);
	gchar *plugins_dir = g_build_filename(vis_dir, "plugins", NULL);
	gchar *plugin_dir = g_build_filename(plugins_dir, "any_plugin", NULL);
	gchar *assets = g_build_filename(plugin_dir, "assets", NULL);
	gchar *model_dir = g_build_filename(assets, "models", NULL);
	gchar *asset = g_build_filename(model_dir, "scene.glb", NULL);
	gchar *source_asset;
	gchar *missing_asset;
	gchar *override_asset;
	gchar *plain_override;
	gchar *expected;
	gchar *path;
	gboolean written;

	g_assert_nonnull(source);
	g_assert_cmpint(g_mkdir_with_parents(model_dir, 0700), ==, 0);
	written = g_file_set_contents(asset, "asset", 5, NULL);
	g_assert_true(written);
	g_unsetenv("XMMS_DATA_DIR");

	source_asset = xmms_vis_plugin_asset_path_from(
		source, "any_plugin", "models/scene.glb");
	g_assert_cmpstr(source_asset, ==, asset);
	g_free(source_asset);

	missing_asset = xmms_vis_plugin_asset_path_from(
		source, "any_plugin", "models/missing.glb");
	expected = g_build_filename(DATA_DIR, "any_plugin", "models",
				    "missing.glb", NULL);
	g_assert_cmpstr(missing_asset, ==, expected);
	g_free(expected);
	g_free(missing_asset);

	g_unsetenv("XMMS_DATA_DIR");
	path = xmms_vis_plugin_asset_path("any_plugin", "models/scene.glb");
	expected = g_build_filename(DATA_DIR, "any_plugin", "models",
				    "scene.glb", NULL);
	g_assert_cmpstr(path, ==, expected);
	g_free(expected);
	g_free(path);

	g_setenv("XMMS_DATA_DIR", "/override/data", TRUE);
	override_asset = xmms_vis_plugin_asset_path_from(
		source, "any_plugin", "models/scene.glb");
	g_assert_cmpstr(override_asset, ==,
			"/override/data/any_plugin/models/scene.glb");
	g_free(override_asset);
	plain_override =
		xmms_vis_plugin_asset_path("any_plugin", "models/scene.glb");
	g_assert_cmpstr(plain_override, ==,
			"/override/data/any_plugin/models/scene.glb");
	g_free(plain_override);

	g_setenv("XMMS_DATA_DIR", "", TRUE);
	path = xmms_vis_plugin_asset_path("any_plugin", "models/scene.glb");
	expected = g_build_filename(DATA_DIR, "any_plugin", "models",
				    "scene.glb", NULL);
	g_assert_cmpstr(path, ==, expected);
	g_free(expected);
	g_free(path);
	g_unsetenv("XMMS_DATA_DIR");

	g_remove(asset);
	g_rmdir(model_dir);
	g_rmdir(assets);
	g_rmdir(plugin_dir);
	g_rmdir(plugins_dir);
	g_rmdir(vis_dir);
	g_rmdir(source);
	g_free(asset);
	g_free(model_dir);
	g_free(assets);
	g_free(plugin_dir);
	g_free(plugins_dir);
	g_free(vis_dir);
	g_free(source);
}

static void test_user_dir(void)
{
	gchar *expected, *path;

	g_unsetenv("XMMS_USER_DIR");
	expected = g_build_filename(g_get_home_dir(), ".xmms", NULL);
	path = xmms_user_dir();
	g_assert_cmpstr(path, ==, expected);
	g_free(expected);
	g_free(path);

	g_setenv("XMMS_USER_DIR", "", TRUE);
	expected = g_build_filename(g_get_home_dir(), ".xmms", "config", NULL);
	path = xmms_user_path("config");
	g_assert_cmpstr(path, ==, expected);
	g_free(expected);
	g_free(path);

	g_setenv("XMMS_USER_DIR", "/host/.xmms", TRUE);
	path = xmms_user_path("config");
	g_assert_cmpstr(path, ==, "/host/.xmms/config");
	g_free(path);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/paths/fallbacks", test_fallbacks);
	g_test_add_func("/paths/overrides", test_overrides);
	g_test_add_func("/paths/vis-plugin-assets", test_vis_plugin_asset_paths);
	g_test_add_func("/paths/user-dir", test_user_dir);
	return g_test_run();
}
