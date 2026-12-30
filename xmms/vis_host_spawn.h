/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_VIS_HOST_SPAWN_H
#define XMMS_VIS_HOST_SPAWN_H

#include <glib.h>

gboolean vis_host_spawn_default(const gchar *host_path, gint session_id,
				const gchar *module_path, GPid *pid_out,
				GError **error);

#endif
