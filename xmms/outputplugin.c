#include <glib.h>

#include "libxmms/xmms_paths.h"
#include "outputplugin.h"

static gchar *existing_plugin_path(gchar *path)
{
	if (g_file_test(path, G_FILE_TEST_EXISTS))
		return path;
	g_free(path);
	return NULL;
}

gchar *output_plugin_find_alsa(const gchar *output_plugin_dir)
{
	const gchar *plugin_dir = XMMS_PLUGIN_DIR;
	gchar *path;

#ifndef XMMS_PORTABLE
#ifdef DEV_PLUGIN_DIR
	path = g_build_filename(XMMS_DEV_PLUGIN_DIR, "Output",
				"libALSA.so", NULL);
	path = existing_plugin_path(path);
	if (path)
		return path;
#endif

#ifdef BUILD_PLUGIN_DIR
	if (!g_file_test(plugin_dir, G_FILE_TEST_IS_DIR))
	{
		path = g_build_filename(BUILD_PLUGIN_DIR, "Output", "alsa",
						".libs", "libALSA.so", NULL);
		path = existing_plugin_path(path);
		if (path)
			return path;
	}
#endif
#endif

	path = g_build_filename(plugin_dir, output_plugin_dir, "libALSA.so", NULL);
	return existing_plugin_path(path);
}

gchar *output_plugin_resolve_default(const gchar *configured,
				     const gchar *output_plugin_dir)
{
	gchar *alsa;

	if (configured && g_file_test(configured, G_FILE_TEST_EXISTS))
		return g_strdup(configured);

	alsa = output_plugin_find_alsa(output_plugin_dir);
	return alsa ? alsa : g_strdup("");
}

