/*  XMMS - Cross-platform multimedia player
 *
 *  The player core owns the vis client host lifecycle (ADR 0007):
 *  enabling a vis host plugin spawns one generic xmms-vis process
 *  with the session id and the module path, disabling terminates it
 *  politely and then forcibly, and a child exiting for any reason
 *  marks that plugin disabled and persists the change. The core exits
 *  with every child it spawned reaped. Playback start and stop never
 *  reach this code: clients poll frames and see inactive frames.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_VIS_HOST_LIFECYCLE_H
#define XMMS_VIS_HOST_LIFECYCLE_H

#include <glib.h>

#include "vis_host_plugins.h"

typedef gboolean (*VisHostSpawnFunc)(const gchar *host_path,
				     gint session_id,
				     const gchar *module_path,
				     GPid *pid_out, GError **error);
/* Reports a host that exited inside the startup grace window. */
typedef void (*VisHostExitReportFunc)(const gchar *module_path,
				      gint wait_status);
typedef void (*VisHostChangeFunc)(const gchar *module_path,
				  gboolean enabled);

void vis_host_lifecycle_init(gint session_id);

void vis_host_lifecycle_shutdown(void);
void vis_host_lifecycle_shutdown_begin(void);
gboolean vis_host_lifecycle_shutdown_pending(void);

gboolean vis_host_lifecycle_enable(const gchar *module_path,
				   GError **error);

gboolean vis_host_lifecycle_disable(const gchar *module_path);

gboolean vis_host_lifecycle_enabled(const gchar *module_path);

gboolean vis_host_lifecycle_show_dialog(const gchar *module_path,
					gboolean about, GError **error);
void vis_host_lifecycle_present_windows(void);

void vis_host_lifecycle_restore(const GList *registry);

void vis_host_lifecycle_set_spawn_func(VisHostSpawnFunc func);
void vis_host_lifecycle_set_exit_report_func(VisHostExitReportFunc func);
void vis_host_lifecycle_set_change_func(VisHostChangeFunc func);

#endif
