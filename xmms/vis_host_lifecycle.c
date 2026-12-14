/*  XMMS - Cross-platform multimedia player
 *
 *  Spawn and teardown of the vis client host processes. The core holds
 *  one child per enabled vis host plugin, writes the enabled set to the
 *  configuration file, and reaps every child on exit (ADR 0007).
 *  Playback start and stop never reach this code: clients poll frames
 *  and see inactive frames.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis_host_lifecycle.h"

#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "libxmms/configfile.h"
#include "vis_host_plugins.h"

#ifndef XMMS_VIS_BUILD_PATH
#define XMMS_VIS_BUILD_PATH NULL
#endif

#define VIS_HOST_LIFECYCLE_ERROR (vis_host_lifecycle_error_quark())

/* How long a SIGTERMed child may linger before SIGKILL. */
#define TERMINATE_ATTEMPTS 100
#define TERMINATE_DELAY_US 20000

typedef struct
{
	gchar *module_path;
	GPid pid;
	guint watch_id;
}
VisHostChild;

static gint session_id;
static gboolean shutting_down;
static gboolean restoring;
static GList *children;
static VisHostSpawnFunc spawn_func;
static VisHostKillFunc kill_func;

static GQuark vis_host_lifecycle_error_quark(void)
{
	return g_quark_from_static_string("vis-host-lifecycle-error-quark");
}

static const gchar *module_basename(const gchar *path)
{
	const gchar *slash;

	if (!path)
		return "";
	slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

static VisHostChild *child_with_path(const gchar *module_path)
{
	GList *node;

	for (node = children; node; node = node->next)
	{
		VisHostChild *child = node->data;

		if (!strcmp(child->module_path, module_path))
			return child;
	}
	return NULL;
}

static void child_free(VisHostChild *child)
{
	g_free(child->module_path);
	g_free(child);
}

/* Resolve the host binary the way the core resolves the auxiliary
 * binaries it launches: next to the core executable, then the build
 * tree, then PATH. */
static gchar *resolve_host_binary(void)
{
	gchar *executable;
	gchar *candidate;

	executable = g_file_read_link("/proc/self/exe", NULL);
	if (executable)
	{
		gchar *directory = g_path_get_dirname(executable);

		candidate = g_build_filename(directory, "xmms-vis", NULL);
		g_free(executable);
		g_free(directory);
		if (g_file_test(candidate, G_FILE_TEST_IS_EXECUTABLE))
			return candidate;
		g_free(candidate);
	}

#ifdef XMMS_VIS_BUILD_PATH
	candidate = g_strdup(XMMS_VIS_BUILD_PATH);
	if (g_file_test(candidate, G_FILE_TEST_IS_EXECUTABLE))
		return candidate;
	g_free(candidate);
#endif

	return g_find_program_in_path("xmms-vis");
}

static gchar *stringify_enabled(void)
{
	GString *list = NULL;
	GList *node;

	for (node = children; node; node = node->next)
	{
		VisHostChild *child = node->data;

		if (!list)
			list = g_string_new(module_basename(child->module_path));
		else
		{
			g_string_append_c(list, ',');
			g_string_append(list,
					module_basename(child->module_path));
		}
	}
	return list ? g_string_free(list, FALSE) : NULL;
}

static gchar *config_file_path(void)
{
	return g_strconcat(g_get_home_dir(), "/.xmms/config", NULL);
}

/* The player core is the sole writer of the configuration file
 * (ADR 0006). The enabled set rides one key there, mirroring the
 * legacy enabled_vplugins conventions: comma-separated basenames,
 * removed when the set is empty. */
static void persist_enabled_set(void)
{
	gchar *filename;
	gchar *directory;
	ConfigFile *cfgfile;
	gchar *list;

	if (restoring)
		return;
	filename = config_file_path();
	directory = g_path_get_dirname(filename);
	g_mkdir_with_parents(directory, 0700);
	cfgfile = xmms_cfg_open_file(filename);
	if (!cfgfile)
		cfgfile = xmms_cfg_new();
	list = stringify_enabled();
	if (list)
	{
		xmms_cfg_write_string(cfgfile, "xmms",
				      "enabled_vis_host_plugins", list);
		g_free(list);
	}
	else
		xmms_cfg_remove_key(cfgfile, "xmms",
				    "enabled_vis_host_plugins");
	xmms_cfg_write_file(cfgfile, filename);
	xmms_cfg_free(cfgfile);
	g_free(directory);
	g_free(filename);
}

static void child_exited_cb(GPid pid, gint status, gpointer data)
{
	VisHostChild *child = data;

	(void) status;
	child->watch_id = 0;
	g_spawn_close_pid(pid);
	children = g_list_remove(children, child);
	child_free(child);
	/* The window is gone for any reason, so the enabled set follows
	 * reality — except while the core itself is going away. */
	if (!shutting_down)
		persist_enabled_set();
}

static gboolean spawn_host(const gchar *host_path, gint host_session,
			   const gchar *module_path, GPid *pid_out,
			   GError **error)
{
	gchar *session_text = g_strdup_printf("%d", host_session);
	const gchar *argv[] = { host_path, "--session", session_text,
				"--plugin", module_path, NULL };
	gboolean spawned;

	spawned = g_spawn_async(NULL, (gchar **) argv, NULL,
				G_SPAWN_DO_NOT_REAP_CHILD |
				G_SPAWN_SEARCH_PATH,
				NULL, NULL, pid_out, error);
	g_free(session_text);
	return spawned;
}

/* Terminate politely, then force if the child lingers. */
static void terminate_host(GPid pid)
{
	gint status = 0;
	guint attempt;

	kill(pid, SIGTERM);
	for (attempt = 0; attempt < TERMINATE_ATTEMPTS; attempt++)
	{
		if (waitpid(pid, &status, WNOHANG) == pid)
			break;
		g_usleep(TERMINATE_DELAY_US);
	}
	if (waitpid(pid, &status, WNOHANG) != pid)
	{
		kill(pid, SIGKILL);
		waitpid(pid, &status, 0);
	}
	g_spawn_close_pid(pid);
}

static void forget_child(VisHostChild *child)
{
	VisHostKillFunc terminate = kill_func ? kill_func : terminate_host;

	if (child->watch_id)
	{
		g_source_remove(child->watch_id);
		child->watch_id = 0;
	}
	terminate(child->pid);
	g_spawn_close_pid(child->pid);
	children = g_list_remove(children, child);
	child_free(child);
	if (!shutting_down)
		persist_enabled_set();
}

void vis_host_lifecycle_init(gint new_session_id)
{
	g_list_free_full(children, (GDestroyNotify) child_free);
	children = NULL;
	session_id = new_session_id;
	shutting_down = FALSE;
	restoring = FALSE;
}

void vis_host_lifecycle_shutdown(void)
{
	shutting_down = TRUE;
	while (children)
		forget_child(children->data);
}

gboolean vis_host_lifecycle_enable(const gchar *module_path, GError **error)
{
	VisHostSpawnFunc spawn = spawn_func ? spawn_func : spawn_host;
	VisHostChild *child;
	gchar *host_path;
	GPid pid = 0;

	g_return_val_if_fail(module_path != NULL, FALSE);
	if (child_with_path(module_path))
		return TRUE;

	host_path = resolve_host_binary();
	if (!host_path)
	{
		g_set_error(error, VIS_HOST_LIFECYCLE_ERROR, 0,
			    "unable to find the xmms-vis binary");
		return FALSE;
	}
	if (!spawn(host_path, session_id, module_path, &pid, error))
	{
		g_free(host_path);
		return FALSE;
	}
	g_free(host_path);

	child = g_new0(VisHostChild, 1);
	child->module_path = g_strdup(module_path);
	child->pid = pid;
	child->watch_id = g_child_watch_add(pid, child_exited_cb, child);
	children = g_list_append(children, child);
	persist_enabled_set();
	return TRUE;
}

static const VisHostPluginEntry *find_entry(const GList *registry,
					    const gchar *name)
{
	const GList *node;

	for (node = registry; node; node = node->next)
	{
		const VisHostPluginEntry *entry = node->data;

		if (!strcmp(module_basename(entry->path), name))
			return entry;
	}
	return NULL;
}

/* Launch every plugin the config remembers as enabled; call after the
 * registry scan and vis_host_lifecycle_init(). Failures are logged
 * only and the rest of the set still launches. The remembered set
 * keeps its names so a missing or failing plugin is retried later. */
void vis_host_lifecycle_restore(const GList *registry)
{
	gchar *filename = config_file_path();
	ConfigFile *cfgfile;
	gchar *list = NULL;
	gchar **names;
	gint i;

	cfgfile = xmms_cfg_open_file(filename);
	g_free(filename);
	if (!cfgfile)
		return;
	if (!xmms_cfg_read_string(cfgfile, "xmms",
				  "enabled_vis_host_plugins", &list))
		list = NULL;
	xmms_cfg_free(cfgfile);
	if (!list)
		return;

	names = g_strsplit(list, ",", -1);
	g_free(list);
	restoring = TRUE;
	for (i = 0; names[i]; i++)
	{
		const VisHostPluginEntry *entry;
		GError *error = NULL;
		gchar *name = g_strstrip(names[i]);

		if (!*name)
			continue;
		entry = find_entry(registry, name);
		if (!entry)
		{
			g_warning("vis host plugin %s is not installed",
				  name);
			continue;
		}
		if (!vis_host_lifecycle_enable(entry->path, &error))
		{
			g_warning("vis host plugin %s (%s): %s",
				  entry->description, name, error->message);
			g_error_free(error);
		}
	}
	restoring = FALSE;
	g_strfreev(names);
}

gboolean vis_host_lifecycle_disable(const gchar *module_path)
{
	VisHostChild *child;

	g_return_val_if_fail(module_path != NULL, FALSE);
	child = child_with_path(module_path);
	if (!child)
		return FALSE;
	forget_child(child);
	return TRUE;
}

gboolean vis_host_lifecycle_enabled(const gchar *module_path)
{
	g_return_val_if_fail(module_path != NULL, FALSE);
	return child_with_path(module_path) != NULL;
}

void vis_host_lifecycle_set_spawn_func(VisHostSpawnFunc func)
{
	spawn_func = func;
}

void vis_host_lifecycle_set_kill_func(VisHostKillFunc func)
{
	kill_func = func;
}
