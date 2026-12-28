/*  XMMS - Cross-platform multimedia player
 *
 *  Control-backend glue for vis host plugins (see vis_host_control.c).
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_VIS_HOST_CONTROL_H
#define XMMS_VIS_HOST_CONTROL_H

#include <glib.h>

void vis_host_control_init(void);
void vis_host_control_shutdown(void);

gboolean vis_host_control_set_enabled(const gchar *identity, gboolean enabled);
gboolean vis_host_control_configure(const gchar *identity);
gboolean vis_host_control_about(const gchar *identity);

#endif
