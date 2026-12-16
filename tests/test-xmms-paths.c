#include <glib.h>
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
	g_test_add_func("/paths/user-dir", test_user_dir);
	return g_test_run();
}
