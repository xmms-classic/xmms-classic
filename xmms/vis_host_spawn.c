/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis_host_spawn.h"

#include "libxmms/trace.h"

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
	environment = g_environ_setenv(environment, "XMMS_TRACE_FILE",
				       xmms_trace_file(), TRUE);
	environment = g_environ_setenv(environment,
				       "XMMS_TRACE_CORRELATION",
				       correlation, TRUE);
	xmms_trace_stage("core.vis-spawn", correlation);
	g_free(correlation);
	return environment;
}

gboolean vis_host_spawn_default(const gchar *host_path, gint session_id,
				const gchar *module_path, GPid *pid_out,
				GError **error)
{
	gchar *session_text = g_strdup_printf("%d", session_id);
	const gchar *argv[] = { host_path, "--session", session_text,
				"--plugin", module_path, NULL };
	gchar **environment = spawn_environment();
	gboolean spawned;

	spawned = g_spawn_async(NULL, (gchar **) argv, environment,
				G_SPAWN_DO_NOT_REAP_CHILD |
				G_SPAWN_SEARCH_PATH,
				NULL, NULL, pid_out, error);
	g_strfreev(environment);
	g_free(session_text);
	return spawned;
}
