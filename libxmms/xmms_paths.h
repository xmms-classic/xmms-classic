#ifndef XMMS_PATHS_H
#define XMMS_PATHS_H

#include <glib.h>
#include <string.h>

static inline const gchar *xmms_path_override(const gchar *env_name,
					      const gchar *fallback)
{
	const gchar *value = g_getenv(env_name);

	return (value && *value) ? value : fallback;
}

static inline gchar *xmms_executable_dir(void)
{
	gchar *executable = g_file_read_link("/proc/self/exe", NULL);
	gchar *directory;

	if (!executable)
		return NULL;
	directory = g_path_get_dirname(executable);
	g_free(executable);
	return directory;
}

/* Resolve target the same way relative to a relocated executable as the
 * configured bindir is to the configured target. */
static inline gchar *xmms_portable_path_from(const gchar *executable_dir,
					     const gchar *bindir,
					     const gchar *target)
{
	gchar *bindir_canonical;
	gchar *target_canonical;
	gchar **bindir_parts;
	gchar **target_parts;
	GString *relative;
	gchar *joined;
	gchar *path;
	guint common = 0;
	guint i;

	if (!target || !*target)
		return NULL;
	if (!executable_dir || !*executable_dir ||
	    !bindir || !g_path_is_absolute(bindir) ||
	    !g_path_is_absolute(target))
		return g_strdup(target);
	bindir_canonical = g_canonicalize_filename(bindir, NULL);
	target_canonical = g_canonicalize_filename(target, NULL);
	bindir_parts = g_strsplit(bindir_canonical, G_DIR_SEPARATOR_S, -1);
	target_parts = g_strsplit(target_canonical, G_DIR_SEPARATOR_S, -1);
	while (bindir_parts[common] && target_parts[common] &&
	       !strcmp(bindir_parts[common], target_parts[common]))
		common++;
	relative = g_string_new(NULL);
	for (i = common; bindir_parts[i]; i++)
	{
		if (!*bindir_parts[i])
			continue;
		if (relative->len)
			g_string_append_c(relative, G_DIR_SEPARATOR);
		g_string_append(relative, "..");
	}
	for (i = common; target_parts[i]; i++)
	{
		if (!*target_parts[i])
			continue;
		if (relative->len)
			g_string_append_c(relative, G_DIR_SEPARATOR);
		g_string_append(relative, target_parts[i]);
	}
	if (!relative->len)
		g_string_append_c(relative, '.');
	joined = g_build_filename(executable_dir, relative->str, NULL);
	path = g_canonicalize_filename(joined, NULL);
	g_free(joined);
	g_string_free(relative, TRUE);
	g_strfreev(target_parts);
	g_strfreev(bindir_parts);
	g_free(target_canonical);
	g_free(bindir_canonical);
	return path;
}

static inline gboolean xmms_program_is_executable(const gchar *path)
{
	return path && *path && g_file_test(path, G_FILE_TEST_IS_EXECUTABLE);
}

static inline gchar *xmms_resolve_helper_from(const gchar *executable_dir,
					      const gchar *name,
					      const gchar *build_path)
{
	gchar *candidate;

	if (executable_dir && *executable_dir)
	{
		candidate = g_build_filename(executable_dir, name, NULL);
		if (xmms_program_is_executable(candidate))
			return candidate;
		g_free(candidate);
	}
#ifndef XMMS_PORTABLE
	if (xmms_program_is_executable(build_path))
		return g_strdup(build_path);
#else
	(void) build_path;
#endif
	candidate = g_find_program_in_path(name);
	if (!xmms_program_is_executable(candidate))
	{
		g_free(candidate);
		return NULL;
	}
	return candidate;
}

static inline gchar *xmms_resolve_helper(const gchar *name,
					 const gchar *build_path)
{
	gchar *directory = xmms_executable_dir();
	gchar *resolved = xmms_resolve_helper_from(directory, name,
						   build_path);

	g_free(directory);
	return resolved;
}

#ifndef DEV_PLUGIN_DIR
#ifdef BUILD_PLUGIN_DIR
#define DEV_PLUGIN_DIR BUILD_PLUGIN_DIR "/plugins"
#endif
#endif

#if defined(XMMS_PORTABLE) && defined(BINDIR)
static inline const gchar *xmms_portable_override(const gchar *env_name,
						   gchar **cache,
						   const gchar *target)
{
	const gchar *value = g_getenv(env_name);
	gchar *directory;

	if (value && *value)
		return value;
	if (*cache)
		return *cache;
	directory = xmms_executable_dir();
	if (directory)
	{
		*cache = xmms_portable_path_from(directory, BINDIR, target);
		g_free(directory);
	}
	if (!*cache)
		*cache = g_strdup(target);
	return *cache;
}
#endif

#ifdef PLUGIN_DIR
#ifdef XMMS_PORTABLE
static inline const gchar *xmms_plugin_dir(void)
{
	static gchar *resolved;

	return xmms_portable_override("XMMS_PLUGIN_DIR", &resolved,
				      PLUGIN_DIR);
}
#define XMMS_PLUGIN_DIR xmms_plugin_dir()
#else
#define XMMS_PLUGIN_DIR xmms_path_override("XMMS_PLUGIN_DIR", PLUGIN_DIR)
#endif
#endif
#if defined(DEV_PLUGIN_DIR) && !defined(XMMS_PORTABLE)
#define XMMS_DEV_PLUGIN_DIR xmms_path_override("XMMS_DEV_PLUGIN_DIR", DEV_PLUGIN_DIR)
#endif
#ifdef DATA_DIR
#ifdef XMMS_PORTABLE
static inline const gchar *xmms_data_dir(void)
{
	static gchar *resolved;

	return xmms_portable_override("XMMS_DATA_DIR", &resolved, DATA_DIR);
}
#define XMMS_DATA_DIR xmms_data_dir()
#else
#define XMMS_DATA_DIR xmms_path_override("XMMS_DATA_DIR", DATA_DIR)
#endif
#endif
#ifdef LOCALEDIR
#ifdef XMMS_PORTABLE
static inline const gchar *xmms_locale_dir(void)
{
	static gchar *resolved;

	return xmms_portable_override("XMMS_LOCALE_DIR", &resolved,
				      LOCALEDIR);
}
#define XMMS_LOCALE_DIR xmms_locale_dir()
#else
#define XMMS_LOCALE_DIR xmms_path_override("XMMS_LOCALE_DIR", LOCALEDIR)
#endif
#endif

#ifdef DATA_DIR
static inline gchar *xmms_vis_plugin_asset_path_from(const gchar *source_dir,
						     const gchar *plugin_name,
						     const gchar *relative_path)
{
	const gchar *data_override = g_getenv("XMMS_DATA_DIR");

	if (data_override && *data_override)
		return g_build_filename(data_override, plugin_name,
					relative_path, NULL);
#ifndef XMMS_PORTABLE
	if (source_dir && *source_dir)
	{
		gchar *source_path = g_build_filename(source_dir, "vis",
						      "plugins", plugin_name,
						      "assets", relative_path,
						      NULL);
		if (g_file_test(source_path, G_FILE_TEST_IS_REGULAR))
			return source_path;
		g_free(source_path);
	}
#else
	(void) source_dir;
#endif
	return g_build_filename(XMMS_DATA_DIR, plugin_name, relative_path, NULL);
}

static inline gchar *xmms_vis_plugin_asset_path(const gchar *plugin_name,
						const gchar *relative_path)
{
#if defined(XMMS_SOURCE_DIR) && !defined(XMMS_PORTABLE)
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
