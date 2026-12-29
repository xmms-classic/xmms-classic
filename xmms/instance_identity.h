/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_INSTANCE_IDENTITY_H
#define XMMS_INSTANCE_IDENTITY_H

#include <glib.h>

void instance_identity_set_session(gint session);
gint instance_identity_session(void);
gboolean instance_identity_is_primary(void);
gchar *instance_identity_playlist_path(void);
const gchar *instance_identity_config_section(void);
const gchar *instance_identity_cover_section(void);

#endif
