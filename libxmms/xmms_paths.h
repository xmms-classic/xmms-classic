#ifndef XMMS_PATHS_H
#define XMMS_PATHS_H

#include <glib.h>

static inline const gchar *xmms_path_override(const gchar *env_name,
					      const gchar *fallback)
{
	const gchar *value = g_getenv(env_name);

	return (value && *value) ? value : fallback;
}

#ifndef DEV_PLUGIN_DIR
#ifdef BUILD_PLUGIN_DIR
#define DEV_PLUGIN_DIR BUILD_PLUGIN_DIR "/plugins"
#endif
#endif

#define XMMS_PLUGIN_DIR xmms_path_override("XMMS_PLUGIN_DIR", PLUGIN_DIR)
#ifdef DEV_PLUGIN_DIR
#define XMMS_DEV_PLUGIN_DIR xmms_path_override("XMMS_DEV_PLUGIN_DIR", DEV_PLUGIN_DIR)
#endif
#define XMMS_DATA_DIR xmms_path_override("XMMS_DATA_DIR", DATA_DIR)
#define XMMS_LOCALE_DIR xmms_path_override("XMMS_LOCALE_DIR", LOCALEDIR)

#ifdef DATA_DIR
static inline gchar *xmms_vis_plugin_asset_path_from(const gchar *source_dir,
						     const gchar *plugin_name,
						     const gchar *relative_path)
{
	const gchar *data_override = g_getenv("XMMS_DATA_DIR");
	gchar *source_path;

	if (data_override && *data_override)
		return g_build_filename(data_override, plugin_name,
					relative_path, NULL);
	if (source_dir && *source_dir)
	{
		source_path = g_build_filename(source_dir, "vis", "plugins",
					       plugin_name, "assets",
					       relative_path, NULL);
		if (g_file_test(source_path, G_FILE_TEST_IS_REGULAR))
			return source_path;
		g_free(source_path);
	}
	return g_build_filename(DATA_DIR, plugin_name, relative_path, NULL);
}

static inline gchar *xmms_vis_plugin_asset_path(const gchar *plugin_name,
						const gchar *relative_path)
{
#ifdef XMMS_SOURCE_DIR
	return xmms_vis_plugin_asset_path_from(XMMS_SOURCE_DIR, plugin_name,
					       relative_path);
#else
	return xmms_vis_plugin_asset_path_from(NULL, plugin_name,
					       relative_path);
#endif
}
#endif

static inline gchar *xmms_user_dir(void)
{
	const gchar *value = g_getenv("XMMS_USER_DIR");

	if (value && *value)
		return g_strdup(value);
	return g_build_filename(g_get_home_dir(), ".xmms", NULL);
}

static inline gchar *xmms_user_path(const gchar *relative)
{
	gchar *dir = xmms_user_dir();
	gchar *path = g_build_filename(dir, relative, NULL);

	g_free(dir);
	return path;
}

#endif
