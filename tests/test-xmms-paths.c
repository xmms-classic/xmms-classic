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

static void test_portable_paths(void)
{
	gchar *path;
	gchar *root;
	gchar *bindir;
	gchar *sibling;
	gboolean written;

	path = xmms_portable_path_from("/relocated/xmms/bin", "/opt/xmms/bin",
				       "/opt/xmms/lib/x86_64-linux-gnu/xmms");
	g_assert_cmpstr(path, ==, "/relocated/xmms/lib/x86_64-linux-gnu/xmms");
	g_free(path);

	path = xmms_portable_path_from("/tmp/xmms ü/root/usr/bin",
				       "/opt/xmms/usr/bin",
				       "/opt/xmms/usr/lib/xmms");
	g_assert_cmpstr(path, ==, "/tmp/xmms ü/root/usr/lib/xmms");
	g_free(path);

	path = xmms_portable_path_from(NULL, "/opt/xmms/bin",
				       "/opt/xmms/share/xmms");
	g_assert_cmpstr(path, ==, "/opt/xmms/share/xmms");
	g_free(path);

	path = xmms_portable_path_from("/relocated/bin", "relative/bin",
				       "/opt/xmms/share/xmms");
	g_assert_cmpstr(path, ==, "/opt/xmms/share/xmms");
	g_free(path);

	root = g_dir_make_tmp("xmms helper ü-XXXXXX", NULL);
	g_assert_nonnull(root);
	bindir = g_build_filename(root, "bin", NULL);
	g_assert_cmpint(g_mkdir(bindir, 0700), ==, 0);
	sibling = g_build_filename(bindir, "xmms-prefs", NULL);
	written = g_file_set_contents(sibling, "#!/bin/sh\n", -1, NULL);
	g_assert_true(written);
	g_assert_cmpint(g_chmod(sibling, 0700), ==, 0);
	{
		gchar *resolved = xmms_resolve_helper_from(
			bindir, "xmms-prefs", "/fallback/xmms-prefs");

		g_assert_cmpstr(resolved, ==, sibling);
		g_free(resolved);
	}
	{
		gchar *resolved = xmms_resolve_helper_from(
			bindir, "xmms-missing-helper", NULL);

		g_assert_null(resolved);
	}
	g_remove(sibling);
	g_rmdir(bindir);
	g_rmdir(root);
	g_free(sibling);
	g_free(bindir);
	g_free(root);
}

static void test_helper_build_path(void)
{
	gchar *root = g_dir_make_tmp("xmms helper build ü-XXXXXX", NULL);
	gchar *empty_dir;
	gchar *build_path;
	gchar *resolved;
	gboolean written;

	g_assert_nonnull(root);
	empty_dir = g_build_filename(root, "bin", NULL);
	build_path = g_build_filename(root, "xmms-vis", NULL);
	g_assert_cmpint(g_mkdir(empty_dir, 0700), ==, 0);
	written = g_file_set_contents(build_path, "#!/bin/sh\n", -1, NULL);
	g_assert_true(written);
	g_assert_cmpint(g_chmod(build_path, 0700), ==, 0);
	resolved = xmms_resolve_helper_from(empty_dir, "xmms-vis",
					    build_path);
	g_assert_cmpstr(resolved, ==, build_path);
	g_free(resolved);
	g_remove(build_path);
	g_rmdir(empty_dir);
	g_rmdir(root);
	g_free(build_path);
	g_free(empty_dir);
	g_free(root);
}

static void test_spaces_and_unicode_paths(void)
{
	gchar *root = g_dir_make_tmp("xmms paths üñïçødé-XXXXXX", NULL);
	gchar *vis_dir = g_build_filename(root, "vis", NULL);
	gchar *plugins_dir = g_build_filename(vis_dir, "plugins", NULL);
	gchar *plugin_dir = g_build_filename(plugins_dir, "any plugin", NULL);
	gchar *assets_dir = g_build_filename(plugin_dir, "assets", NULL);
	gchar *models_dir = g_build_filename(assets_dir, "models", NULL);
	gchar *asset = g_build_filename(models_dir, "spaced scene ü.glb", NULL);
	gchar *user_dir = g_build_filename(root, "user dir ü", NULL);
	gchar *path;
	gchar *expected;
	gboolean written;

	g_assert_nonnull(root);
	g_assert_cmpint(g_mkdir_with_parents(models_dir, 0700), ==, 0);
	written = g_file_set_contents(asset, "asset", 5, NULL);
	g_assert_true(written);

	g_unsetenv("XMMS_DATA_DIR");
	path = xmms_vis_plugin_asset_path_from(
		root, "any plugin", "models/spaced scene ü.glb");
	g_assert_cmpstr(path, ==, asset);
	g_free(path);

	g_setenv("XMMS_DATA_DIR", "/override data/ü", TRUE);
	path = xmms_vis_plugin_asset_path_from(
		root, "any plugin", "models/spaced scene ü.glb");
	expected = g_build_filename("/override data/ü", "any plugin",
				    "models/spaced scene ü.glb", NULL);
	g_assert_cmpstr(path, ==, expected);
	g_free(expected);
	g_free(path);
	g_unsetenv("XMMS_DATA_DIR");

	g_setenv("XMMS_USER_DIR", user_dir, TRUE);
	path = xmms_user_path("config file ü");
	expected = g_build_filename(user_dir, "config file ü", NULL);
	g_assert_cmpstr(path, ==, expected);
	g_free(expected);
	g_free(path);
	g_unsetenv("XMMS_USER_DIR");

	g_remove(asset);
	g_rmdir(models_dir);
	g_rmdir(assets_dir);
	g_rmdir(plugin_dir);
	g_rmdir(plugins_dir);
	g_rmdir(vis_dir);
	g_rmdir(root);
	g_free(user_dir);
	g_free(asset);
	g_free(models_dir);
	g_free(assets_dir);
	g_free(plugin_dir);
	g_free(plugins_dir);
	g_free(vis_dir);
	g_free(root);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/paths/fallbacks", test_fallbacks);
	g_test_add_func("/paths/overrides", test_overrides);
	g_test_add_func("/paths/portable-relative", test_portable_paths);
	g_test_add_func("/paths/helper-build-path", test_helper_build_path);
	g_test_add_func("/paths/vis-plugin-assets", test_vis_plugin_asset_paths);
	g_test_add_func("/paths/user-dir", test_user_dir);
	g_test_add_func("/paths/spaces-and-unicode",
			test_spaces_and_unicode_paths);
	return g_test_run();
}
