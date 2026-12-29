/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_CTRLPROTO_CLIENT_H
#define XMMS_CTRLPROTO_CLIENT_H

#include <glib.h>

#define XMMS_CTRL_CLIENT_CAP_INBAND	(1u << 0)
#define XMMS_CTRL_CLIENT_CAP_INBAND_TOKEN "inband"

guint32 xmms_ctrl_client_capabilities_parse(const gchar *tokens);

#endif
