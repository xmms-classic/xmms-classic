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
#include "libxmms/trace.h"
#include "libxmms/xmms_paths.h"
#include "vis_host_plugins.h"

#ifndef XMMS_VIS_BUILD_PATH
#define XMMS_VIS_BUILD_PATH NULL
#endif

#define VIS_HOST_LIFECYCLE_ERROR (vis_host_lifecycle_error_quark())

/* How long a SIGTERMed child may linger before SIGKILL, in total. */
#define TERMINATE_GRACE_US (250 * 1000)
#define TERMINATE_POLL_US 20000
/* An interactive enable that dies this soon failed to start. */
#define STARTUP_GRACE_US (2 * G_TIME_SPAN_SECOND)

typedef struct
{
	gchar *module_path;
	GPid pid;
	guint watch_id;
	guint escalate_id;
	gint64 spawned_at;
	gboolean interactive;
	gboolean stopping;
	gboolean reaped;
}
VisHostChild;

static gint session_id;
static gboolean shutting_down;
static gboolean restoring;
static GList *children;
static guint shutdown_escalate_id;
static VisHostSpawnFunc spawn_func;
static VisHostExitReportFunc exit_report_func;

static GQuark vis_host_lifecycle_error_quark(void)
{
	return g_quark_from_static_string("vis-host-lifecycle-error-quark");
}

static const gchar *module_basename(const gchar *path)
{
	const gchar *slash = path ? strrchr(path, '/') : NULL;

	return slash ? slash + 1 : (path ? path : "");
}

static VisHostChild *child_with_path(const gchar *module_path)
{
	GList *node;

	for (node = children; node; node = node->next)
	{
		VisHostChild *child = node->data;

		if (!child->stopping && !strcmp(child->module_path, module_path))
			return child;
	}
	return NULL;
}

static void child_free(VisHostChild *child)
{
	g_free(child->module_path);
	g_free(child);
}

static gchar *resolve_host_binary(void)
{
	return xmms_resolve_helper("xmms-vis", XMMS_VIS_BUILD_PATH);
}

static gchar *stringify_enabled(void)
{
	GString *list = NULL;
	GList *node;

	for (node = children; node; node = node->next)
	{
		VisHostChild *child = node->data;

		if (child->stopping)
			continue;
		if (!list)
			list = g_string_new(module_basename(child->module_path));
		else
		{
			g_string_append_c(list, ',');
			g_string_append(list, module_basename(child->module_path));
		}
	}
	return list ? g_string_free(list, FALSE) : NULL;
}

/* The player core is the sole writer of the configuration file
 * (ADR 0006). The enabled set rides one key there, mirroring the
 * legacy enabled_vplugins conventions: comma-separated basenames,
 * removed when the set is empty. */
static void persist_enabled_set(void)
{
	ConfigFile *cfgfile;
	gchar *list;

	if (restoring)
		return;
	cfgfile = xmms_cfg_open_default_file();
	list = stringify_enabled();
	if (list)
	{
		xmms_cfg_write_string(cfgfile, "xmms", "enabled_vis_host_plugins", list);
		g_free(list);
	}
	else
		xmms_cfg_remove_key(cfgfile, "xmms", "enabled_vis_host_plugins");
	xmms_cfg_write_default_file(cfgfile);
	xmms_cfg_free(cfgfile);
}

static void child_exited_cb(GPid pid, gint status, gpointer data)
{
	VisHostChild *child = data;
	gboolean report;

	child->watch_id = 0;
	if (child->escalate_id)
	{
		g_source_remove(child->escalate_id);
		child->escalate_id = 0;
	}
	g_spawn_close_pid(pid);
	children = g_list_remove(children, child);
	if (shutting_down && !children && shutdown_escalate_id)
	{
		g_source_remove(shutdown_escalate_id);
		shutdown_escalate_id = 0;
	}
	/* An active window is gone for any reason, so the enabled set
	 * follows reality — except while the core itself is going away. */
	report = !child->stopping && exit_report_func &&
		 child->interactive && !shutting_down &&
		 g_get_monotonic_time() - child->spawned_at <
			 STARTUP_GRACE_US;
	if (!shutting_down && !child->stopping)
		persist_enabled_set();
	if (report)
		exit_report_func(child->module_path, status);
	child_free(child);
}

/* Only a child that ignored SIGTERM for the whole grace gets SIGKILL. */
static gboolean escalate_cb(gpointer data)
{
	VisHostChild *child = data;

	child->escalate_id = 0;
	kill(child->pid, SIGKILL);
	return G_SOURCE_REMOVE;
}

static gboolean shutdown_escalate_cb(gpointer data)
{
	GList *node;
	(void) data;
	shutdown_escalate_id = 0;
	for (node = children; node; node = node->next)
		if (!((VisHostChild *) node->data)->reaped)
			kill(((VisHostChild *) node->data)->pid, SIGKILL);
	return G_SOURCE_REMOVE;
}

/* A traced spawn joins the client to this trace file and correlation. */
static gchar **spawn_environment(void)
{
	gchar *correlation;
	gchar **environment;

	if (!xmms_trace_enabled())
		return NULL;
	correlation = xmms_trace_new_correlation();
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "XMMS_TRACE", "1", TRUE);
	environment = g_environ_setenv(environment, "XMMS_TRACE_FILE", xmms_trace_file(), TRUE);
	environment = g_environ_setenv(environment, "XMMS_TRACE_CORRELATION", correlation, TRUE);
	xmms_trace_stage("core.vis-spawn", correlation);
	g_free(correlation);
	return environment;
}

static gboolean spawn_host(const gchar *host_path, gint host_session,
			   const gchar *module_path, GPid *pid_out,
			   GError **error)
{
	gchar *session_text = g_strdup_printf("%d", host_session);
	const gchar *argv[] = { host_path, "--session", session_text, "--plugin", module_path, NULL };
	gchar **environment = spawn_environment();
	gboolean spawned;

	spawned = g_spawn_async(NULL, (gchar **) argv, environment, G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH, NULL, NULL, pid_out, error);
	g_strfreev(environment);
	g_free(session_text);
	return spawned;
}

static void detach_watch(VisHostChild *child)
{
	if (child->watch_id)
	{
		g_source_remove(child->watch_id);
		child->watch_id = 0;
	}
	if (child->escalate_id)
	{
		g_source_remove(child->escalate_id);
		child->escalate_id = 0;
	}
}

void vis_host_lifecycle_init(gint new_session_id)
{
	if (children)
		vis_host_lifecycle_shutdown();
	session_id = new_session_id;
	shutting_down = FALSE;
	restoring = FALSE;
}

void vis_host_lifecycle_shutdown_begin(void)
{
	GList *node;
	if (shutting_down)
		return;
	shutting_down = TRUE;
	for (node = children; node; node = node->next)
	{
		VisHostChild *child = node->data;

		if (child->escalate_id)
		{
			g_source_remove(child->escalate_id);
			child->escalate_id = 0;
		}
		child->stopping = TRUE;
		if (!child->reaped)
			kill(child->pid, SIGTERM);
	}
	if (children && !shutdown_escalate_id)
		shutdown_escalate_id = g_timeout_add(TERMINATE_GRACE_US / 1000, shutdown_escalate_cb, NULL);
}

gboolean vis_host_lifecycle_shutdown_pending(void)
{
	return children != NULL;
}

/* Exit is the final fallback: signal every child before a single shared
 * bounded wait, then force and reap whatever still remains. */
void vis_host_lifecycle_shutdown(void)
{
	GList *node;
	gint64 deadline;

	vis_host_lifecycle_shutdown_begin();
	if (shutdown_escalate_id)
	{
		g_source_remove(shutdown_escalate_id);
		shutdown_escalate_id = 0;
	}
	for (node = children; node; node = node->next)
		detach_watch(node->data);
	deadline = g_get_monotonic_time() + TERMINATE_GRACE_US;
	while (g_get_monotonic_time() < deadline)
	{
		gboolean lingering = FALSE;

		for (node = children; node; node = node->next)
		{
			VisHostChild *child = node->data;
			gint status;

			if (child->reaped)
				continue;
			if (waitpid(child->pid, &status, WNOHANG) == child->pid)
				child->reaped = TRUE;
			else
				lingering = TRUE;
		}
		if (!lingering)
			break;
		g_usleep(TERMINATE_POLL_US);
	}
	for (node = children; node; node = node->next)
	{
		VisHostChild *child = node->data;
		gint status;

		if (!child->reaped)
		{
			kill(child->pid, SIGKILL);
			waitpid(child->pid, &status, 0);
		}
		g_spawn_close_pid(child->pid);
	}
	g_list_free_full(children, (GDestroyNotify) child_free);
	children = NULL;
}

gboolean vis_host_lifecycle_enable(const gchar *module_path, GError **error)
{
	VisHostSpawnFunc spawn = spawn_func ? spawn_func : spawn_host;
	VisHostChild *child;
	gchar *host_path;
	GPid pid = 0;

	g_return_val_if_fail(module_path != NULL, FALSE);
	if (shutting_down)
	{
		g_set_error(error, VIS_HOST_LIFECYCLE_ERROR, 0, "player is shutting down");
		return FALSE;
	}
	if (child_with_path(module_path))
		return TRUE;

	host_path = resolve_host_binary();
	if (!host_path)
	{
		g_set_error(error, VIS_HOST_LIFECYCLE_ERROR, 0, "unable to find the xmms-vis binary");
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
	child->spawned_at = g_get_monotonic_time();
	child->interactive = !restoring;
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
	ConfigFile *cfgfile;
	gchar *list = NULL;
	gchar **names;
	gint i;

	cfgfile = xmms_cfg_open_default_file();
	if (!xmms_cfg_read_string(cfgfile, "xmms", "enabled_vis_host_plugins", &list))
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
			g_warning("vis host plugin %s is not installed", name);
			continue;
		}
		if (!vis_host_lifecycle_enable(entry->path, &error))
		{
			g_warning("vis host plugin %s (%s): %s", entry->description, name, error->message);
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
	/* Request orderly shutdown now; the child watch reaps it and the
	 * escalation timeout forces only a child that lingers. */
	child->stopping = TRUE;
	kill(child->pid, SIGTERM);
	child->escalate_id = g_timeout_add(TERMINATE_GRACE_US / 1000,
					   escalate_cb, child);
	persist_enabled_set();
	return TRUE;
}

gboolean vis_host_lifecycle_enabled(const gchar *module_path)
{
	g_return_val_if_fail(module_path != NULL, FALSE);
	return child_with_path(module_path) != NULL;
}

void vis_host_lifecycle_present_windows(void)
{
	GList *node;

	for (node = children; node; node = node->next)
	{
		VisHostChild *child = node->data;

		if (child->pid > 0)
			kill(child->pid, SIGUSR1);
	}
}

gboolean vis_host_lifecycle_show_dialog(const gchar *module_path,
					gboolean about, GError **error)
{
	gchar *host_path;
	const gchar *action = about ? "--about" : "--configure";
	const gchar *argv[5];
	gboolean spawned;

	g_return_val_if_fail(module_path != NULL, FALSE);
	host_path = resolve_host_binary();
	if (!host_path)
	{
		g_set_error(error, VIS_HOST_LIFECYCLE_ERROR, 0, "unable to find the xmms-vis binary");
		return FALSE;
	}
	argv[0] = host_path;
	argv[1] = "--plugin";
	argv[2] = module_path;
	argv[3] = action;
	argv[4] = NULL;
	spawned = g_spawn_async(NULL, (gchar **) argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, error);
	g_free(host_path);
	return spawned;
}

void vis_host_lifecycle_set_spawn_func(VisHostSpawnFunc func)
{
	spawn_func = func;
}

void vis_host_lifecycle_set_exit_report_func(VisHostExitReportFunc func)
{
	exit_report_func = func;
}
