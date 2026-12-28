#include <glib.h>
#include <glib/gstdio.h>

#include "../xmms/outputplugin.h"

static void test_finds_alsa_from_the_development_root(void)
{
	gchar *system_dir = g_dir_make_tmp("xmms-outputplugin-system-XXXXXX",
					   NULL);
	gchar *system_output = g_build_filename(system_dir, "Output", NULL);
	gchar *system_alsa = g_build_filename(system_output, "libALSA.so", NULL);
	gchar *expected;
	gchar *actual;
	gboolean written;

	g_assert_nonnull(system_dir);
	g_mkdir_with_parents(system_output, 0700);
	written = g_file_set_contents(system_alsa, "", 0, NULL);
	g_assert_true(written);
	g_setenv("XMMS_PLUGIN_DIR", system_dir, TRUE);
	g_unsetenv("XMMS_DEV_PLUGIN_DIR");

	expected = g_build_filename(DEV_PLUGIN_DIR, "Output", "libALSA.so",
				    NULL);
	actual = output_plugin_find_alsa("Output");

	g_assert_cmpstr(actual, ==, expected);

	g_unsetenv("XMMS_PLUGIN_DIR");
	g_remove(system_alsa);
	g_rmdir(system_output);
	g_rmdir(system_dir);
	g_free(actual);
	g_free(expected);
	g_free(system_alsa);
	g_free(system_output);
	g_free(system_dir);
}

static void test_resolve_default_keeps_an_existing_plugin(void)
{
	gchar *dir = g_dir_make_tmp("xmms-outputplugin-XXXXXX", NULL);
	gchar *path = g_build_filename(dir, "libcustom.so", NULL);
	gchar *actual;
	gchar *expected;

	g_assert_nonnull(dir);
	if (!g_file_set_contents(path, "", 0, NULL))
		g_error("could not create %s", path);

	actual = output_plugin_resolve_default(path, "Output");
	expected = g_strdup(path);

	g_assert_cmpstr(actual, ==, expected);
	g_remove(path);
	g_rmdir(dir);
	g_free(actual);
	g_free(expected);
	g_free(path);
	g_free(dir);
}

static void test_resolve_default_preserves_missing_plugin(void)
{
	gchar *actual = output_plugin_resolve_default("/nonexistent/libOSS.so",
						      "Output");
	gchar *expected = g_strdup("/nonexistent/libOSS.so");

	g_assert_cmpstr(actual, ==, expected);
	g_free(actual);
	g_free(expected);
	actual = output_plugin_resolve_default("libOSS.so", "Output");
	g_assert_cmpstr(actual, ==, "libOSS.so");
	g_free(actual);
}

static void test_resolve_default_without_selection_uses_alsa(void)
{
	gchar *actual = output_plugin_resolve_default(NULL, "Output");
	gchar *expected = output_plugin_find_alsa("Output");

	g_assert_cmpstr(actual, ==, expected);
	g_free(actual);
	g_free(expected);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/outputplugin/finds-alsa-from-development-root",
			test_finds_alsa_from_the_development_root);
	g_test_add_func("/outputplugin/resolve-default-keeps-existing",
			test_resolve_default_keeps_an_existing_plugin);
	g_test_add_func("/outputplugin/resolve-default-preserves-missing",
			test_resolve_default_preserves_missing_plugin);
	g_test_add_func("/outputplugin/resolve-default-unset-uses-alsa",
			test_resolve_default_without_selection_uses_alsa);

	return g_test_run();
}
