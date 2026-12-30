#include <glib.h>
#include <glib/gstdio.h>

#define XMMS_PORTABLE 1
#define BINDIR "/opt/xmms/bin"
#define PLUGIN_DIR "/opt/xmms/lib/xmms-lib/xmms"
#define DATA_DIR "/opt/xmms/share/xmms"
#define LOCALEDIR "/opt/xmms/share/locale"
#define DEV_PLUGIN_DIR "/build/plugins"
#define XMMS_SOURCE_DIR "/source"
#define XMMS_BUILD_DIR "/source/build/debug"

#include "libxmms/xmms_paths.h"
#include "libxmms/xmms_worktree_profile.h"

static void test_portable_defaults(void)
{
	gchar *exe_dir = xmms_executable_dir();
	gchar *plugin_dir;
	gchar *data_dir;
	gchar *locale_dir;

	g_assert_nonnull(exe_dir);
	plugin_dir = xmms_portable_path_from(exe_dir, BINDIR, PLUGIN_DIR);
	data_dir = xmms_portable_path_from(exe_dir, BINDIR, DATA_DIR);
	locale_dir = xmms_portable_path_from(exe_dir, BINDIR, LOCALEDIR);
	g_unsetenv("XMMS_PLUGIN_DIR");
	g_unsetenv("XMMS_DATA_DIR");
	g_unsetenv("XMMS_LOCALE_DIR");
	g_assert_cmpstr(XMMS_PLUGIN_DIR, ==, plugin_dir);
	g_assert_cmpstr(XMMS_DATA_DIR, ==, data_dir);
	g_assert_cmpstr(XMMS_LOCALE_DIR, ==, locale_dir);
	g_free(locale_dir);
	g_free(data_dir);
	g_free(plugin_dir);
	g_free(exe_dir);
}

static void test_portable_overrides(void)
{
	g_setenv("XMMS_PLUGIN_DIR", "/override/plugins", TRUE);
	g_setenv("XMMS_DATA_DIR", "/override/data", TRUE);
	g_setenv("XMMS_LOCALE_DIR", "/override/locale", TRUE);
	g_assert_cmpstr(XMMS_PLUGIN_DIR, ==, "/override/plugins");
	g_assert_cmpstr(XMMS_DATA_DIR, ==, "/override/data");
	g_assert_cmpstr(XMMS_LOCALE_DIR, ==, "/override/locale");
	g_unsetenv("XMMS_PLUGIN_DIR");
	g_unsetenv("XMMS_DATA_DIR");
	g_unsetenv("XMMS_LOCALE_DIR");
}

static void test_portable_helpers(void)
{
	gchar *root = g_dir_make_tmp("xmms portable helpers-XXXXXX", NULL);
	gchar *bindir;
	gchar *build_path;
	gchar *sibling;
	gchar *resolved;
	gboolean written;

	g_assert_nonnull(root);
	bindir = g_build_filename(root, "bin", NULL);
	build_path = g_build_filename(root, "build-xmms-vis", NULL);
	sibling = g_build_filename(bindir, "xmms-vis", NULL);
	g_assert_cmpint(g_mkdir(bindir, 0700), ==, 0);
	written = g_file_set_contents(build_path, "#!/bin/sh\n", -1, NULL);
	g_assert_true(written);
	g_assert_cmpint(g_chmod(build_path, 0700), ==, 0);
	resolved = xmms_resolve_helper_from(bindir, "xmms-vis", build_path);
	g_assert_null(resolved);
	written = g_file_set_contents(sibling, "#!/bin/sh\n", -1, NULL);
	g_assert_true(written);
	g_assert_cmpint(g_chmod(sibling, 0700), ==, 0);
	resolved = xmms_resolve_helper_from(bindir, "xmms-vis", build_path);
	g_assert_cmpstr(resolved, ==, sibling);
	g_free(resolved);
	g_remove(sibling);
	g_remove(build_path);
	g_rmdir(bindir);
	g_rmdir(root);
	g_free(sibling);
	g_free(build_path);
	g_free(bindir);
	g_free(root);
}

static void test_portable_vis_assets(void)
{
	gchar *exe_dir = xmms_executable_dir();
	gchar *data_dir;
	gchar *expected;
	gchar *path;

	g_assert_nonnull(exe_dir);
	data_dir = xmms_portable_path_from(exe_dir, BINDIR, DATA_DIR);
	g_unsetenv("XMMS_DATA_DIR");
	path = xmms_vis_plugin_asset_path_from(
		"/source", "any_plugin", "models/scene.glb");
	expected = g_build_filename(data_dir, "any_plugin", "models",
				    "scene.glb", NULL);
	g_assert_cmpstr(path, ==, expected);
	g_free(expected);
	g_free(path);
	g_free(data_dir);
	g_free(exe_dir);
}

static void test_portable_worktree_profile_skip(void)
{
	GError *error = NULL;
	const gchar *user;

	g_unsetenv("XMMS_USER_DIR");
	g_unsetenv("TMPDIR");
	g_unsetenv("XMMS_CONFIG");
	g_assert_true(xmms_worktree_profile_apply(
		"/source/build/debug/xmms/xmms-classic", &error));
	g_assert_no_error(error);
	user = g_getenv("XMMS_USER_DIR");
	g_assert_null(user);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/paths/portable-defaults", test_portable_defaults);
	g_test_add_func("/paths/portable-overrides", test_portable_overrides);
	g_test_add_func("/paths/portable-helpers", test_portable_helpers);
	g_test_add_func("/paths/portable-vis-assets", test_portable_vis_assets);
	g_test_add_func("/paths/portable-worktree-skip",
			test_portable_worktree_profile_skip);
	return g_test_run();
}
