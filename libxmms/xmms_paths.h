#ifndef XMMS_PATHS_H
#define XMMS_PATHS_H

#include <glib.h>

static inline const gchar *xmms_path_override(const gchar *env_name,
					      const gchar *fallback)
{
	const gchar *value = g_getenv(env_name);

	return (value && *value) ? value : fallback;
}

#define XMMS_PLUGIN_DIR xmms_path_override("XMMS_PLUGIN_DIR", PLUGIN_DIR)
#define XMMS_DATA_DIR xmms_path_override("XMMS_DATA_DIR", DATA_DIR)
#define XMMS_LOCALE_DIR xmms_path_override("XMMS_LOCALE_DIR", LOCALEDIR)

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
