#ifndef XMMS_WORKTREE_PROFILE_H
#define XMMS_WORKTREE_PROFILE_H

#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#define XMMS_WORKTREE_PROFILE_TEST_ISOLATION "XMMS_TEST_ISOLATION"

static inline gboolean xmms_worktree_profile_test_isolated(void)
{
	const gchar *value = g_getenv(XMMS_WORKTREE_PROFILE_TEST_ISOLATION);

	return value && *value;
}

static inline gboolean xmms_worktree_profile_env_overridden(void)
{
	const gchar *value = g_getenv("XMMS_USER_DIR");

	return value && *value;
}

static inline gboolean xmms_worktree_profile_path_is_build(const gchar *path,
							   const gchar *build_dir)
{
	gchar *canonical_path;
	gchar *canonical_build;
	gsize length;
	gboolean result;

	if (!path || !*path || !build_dir || !*build_dir)
		return FALSE;
	canonical_path = g_canonicalize_filename(path, NULL);
	canonical_build = g_canonicalize_filename(build_dir, NULL);
	length = strlen(canonical_build);
	result = strncmp(canonical_path, canonical_build, length) == 0 &&
		 canonical_path[length] == G_DIR_SEPARATOR &&
		 canonical_path[length + 1] != '\0';
	g_free(canonical_path);
	g_free(canonical_build);
	return result;
}

static inline gchar *xmms_worktree_profile_executable_from(const gchar *self_exe,
							   const gchar *argv0)
{
	gchar *found;
	gchar *canonical;

	if (self_exe && *self_exe)
		return g_canonicalize_filename(self_exe, NULL);
	if (argv0 && *argv0)
	{
		if (strchr(argv0, G_DIR_SEPARATOR))
			return g_canonicalize_filename(argv0, NULL);
		found = g_find_program_in_path(argv0);
		if (found)
		{
			canonical = g_canonicalize_filename(found, NULL);
			g_free(found);
			return canonical;
		}
	}
	return NULL;
}

static inline gchar *xmms_worktree_profile_executable(const gchar *argv0)
{
	gchar *self_exe = g_file_read_link("/proc/self/exe", NULL);
	gchar *executable =
		xmms_worktree_profile_executable_from(self_exe, argv0);

	g_free(self_exe);
	return executable;
}

static inline gboolean xmms_worktree_profile_parse(const gchar *output,
						   gchar **user_dir,
						   gchar **tmp_dir)
{
	gchar **lines;
	gchar *id = NULL;
	gchar *user = NULL;
	gchar *tmp = NULL;
	guint i;
	gboolean result = FALSE;

	*user_dir = NULL;
	*tmp_dir = NULL;
	if (!output)
		return FALSE;
	lines = g_strsplit(output, "\n", -1);
	for (i = 0; lines[i]; i++)
	{
		if (g_str_has_prefix(lines[i], "id="))
			id = lines[i] + 3;
		else if (g_str_has_prefix(lines[i], "user_dir="))
			user = lines[i] + 9;
		else if (g_str_has_prefix(lines[i], "tmp_dir="))
			tmp = lines[i] + 8;
	}
	if (id && *id && user && *user && tmp && *tmp &&
	    g_path_is_absolute(user) && g_path_is_absolute(tmp) &&
	    strcmp(user, tmp) != 0 &&
	    g_file_test(user, G_FILE_TEST_IS_DIR) &&
	    g_file_test(tmp, G_FILE_TEST_IS_DIR) &&
	    !g_file_test(user, G_FILE_TEST_IS_SYMLINK) &&
	    !g_file_test(tmp, G_FILE_TEST_IS_SYMLINK) &&
	    g_access(user, R_OK | W_OK | X_OK) == 0 &&
	    g_access(tmp, R_OK | W_OK | X_OK) == 0)
	{
		*user_dir = g_strdup(user);
		*tmp_dir = g_strdup(tmp);
		result = TRUE;
	}
	g_strfreev(lines);
	return result;
}

static inline void xmms_worktree_profile_apply_environment(const gchar *user_dir,
							   const gchar *tmp_dir)
{
	g_setenv("XMMS_USER_DIR", user_dir, TRUE);
	g_setenv("TMPDIR", tmp_dir, TRUE);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
}

static inline void xmms_worktree_profile_resolve_environment(
	const gchar *override_user, const gchar *base_user,
	const gchar *base_tmp, gchar **user_dir, gchar **tmp_dir)
{
	gchar *parent;
	gchar *parent_name;
	gchar *user_name;
	gchar *mcp_tmp;
	gboolean use_mcp_tmp = FALSE;

	if (!override_user || !*override_user)
	{
		*user_dir = g_strdup(base_user);
		*tmp_dir = g_strdup(base_tmp);
		return;
	}
	*user_dir = g_strdup(override_user);
	parent = g_path_get_dirname(override_user);
	parent_name = g_path_get_basename(parent);
	user_name = g_path_get_basename(override_user);
	mcp_tmp = g_build_filename(parent, "tmp", NULL);
	if (strcmp(parent_name, "mcp") == 0 &&
	    strcmp(user_name, "user") == 0 &&
	    g_file_test(mcp_tmp, G_FILE_TEST_IS_DIR) &&
	    !g_file_test(mcp_tmp, G_FILE_TEST_IS_SYMLINK))
		use_mcp_tmp = TRUE;
	*tmp_dir = g_strdup(use_mcp_tmp ? mcp_tmp : base_tmp);
	g_free(mcp_tmp);
	g_free(user_name);
	g_free(parent_name);
	g_free(parent);
}

static inline gboolean xmms_worktree_profile_apply(const gchar *argv0,
						   GError **error)
{
#if !defined(XMMS_PORTABLE) && defined(XMMS_SOURCE_DIR) && defined(XMMS_BUILD_DIR)
	gchar *executable;
	gchar *source_dir;
	gchar *script;
	gchar *out = NULL;
	gchar *err = NULL;
	gchar *base_user_dir = NULL;
	gchar *base_tmp_dir = NULL;
	gchar *user_dir = NULL;
	gchar *tmp_dir = NULL;
	gint wait_status = 0;
	GError *spawn_error = NULL;
	GError *status_error = NULL;
	const gchar *argv[4];
	gboolean result = FALSE;

	if (xmms_worktree_profile_test_isolated())
		return TRUE;
	executable = xmms_worktree_profile_executable(argv0);
	if (!executable)
		return TRUE;
	if (!xmms_worktree_profile_path_is_build(executable, XMMS_BUILD_DIR))
	{
		g_free(executable);
		return TRUE;
	}
	g_free(executable);
	source_dir = g_canonicalize_filename(XMMS_SOURCE_DIR, NULL);
	script = g_build_filename(source_dir, ".git", NULL);
	if (!g_file_test(script, G_FILE_TEST_EXISTS))
	{
		g_free(script);
		g_free(source_dir);
		return TRUE;
	}
	g_free(script);
	script = g_build_filename(source_dir, "tools", "worktree-profile.sh",
				  NULL);
	if (!g_file_test(script, G_FILE_TEST_IS_REGULAR))
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
			    "cannot establish worktree profile: missing %s",
			    script);
		g_free(script);
		g_free(source_dir);
		return FALSE;
	}
	argv[0] = "sh";
	argv[1] = script;
	argv[2] = "ensure";
	argv[3] = NULL;
	if (!g_spawn_sync(source_dir, (gchar **) argv, NULL,
			  G_SPAWN_SEARCH_PATH, NULL, NULL, &out, &err,
			  &wait_status, &spawn_error))
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
			    "cannot establish worktree profile: %s",
			    spawn_error ? spawn_error->message : "spawn failed");
		g_clear_error(&spawn_error);
	}
	else if (!g_spawn_check_wait_status(wait_status, &status_error))
	{
		gchar *detail = err ? g_strstrip(err) : NULL;

		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
			    "cannot establish worktree profile: %s",
			    detail && *detail ? detail :
			    (status_error ? status_error->message :
			    "worktree-profile.sh failed"));
		g_clear_error(&status_error);
	}
	else if (!xmms_worktree_profile_parse(out, &base_user_dir,
						    &base_tmp_dir))
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
			    "cannot establish worktree profile: invalid profile paths from %s",
			    script);
	}
	else
	{
		xmms_worktree_profile_resolve_environment(
			g_getenv("XMMS_USER_DIR"), base_user_dir,
			base_tmp_dir, &user_dir, &tmp_dir);
		xmms_worktree_profile_apply_environment(user_dir, tmp_dir);
		result = TRUE;
	}
	g_free(user_dir);
	g_free(tmp_dir);
	g_free(base_user_dir);
	g_free(base_tmp_dir);
	g_free(out);
	g_free(err);
	g_free(script);
	g_free(source_dir);
	return result;
#else
	(void) argv0;
	(void) error;
	return TRUE;
#endif
}

#endif
