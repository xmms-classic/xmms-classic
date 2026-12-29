/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "instance_identity.h"
#include "libxmms/xmms_paths.h"

static gint identity_session;
static gchar *config_section;
static gchar *cover_section;

static void update_sections(void)
{
	g_free(config_section);
	g_free(cover_section);
	if (identity_session <= 0)
	{
		config_section = g_strdup("xmms");
		cover_section = g_strdup("coverviewerxp");
	}
	else
	{
		config_section = g_strdup_printf("xmms.session.%d",
						 identity_session);
		cover_section = g_strdup_printf("coverviewerxp.session.%d",
						identity_session);
	}
}

void instance_identity_set_session(gint session)
{
	if (session < 0)
		session = 0;
	if (session == identity_session && config_section)
		return;
	identity_session = session;
	update_sections();
}

gint instance_identity_session(void)
{
	return identity_session;
}

gboolean instance_identity_is_primary(void)
{
	return identity_session <= 0;
}

const gchar *instance_identity_config_section(void)
{
	if (!config_section)
		update_sections();
	return config_section;
}

const gchar *instance_identity_cover_section(void)
{
	if (!cover_section)
		update_sections();
	return cover_section;
}

gchar *instance_identity_playlist_path(void)
{
	gchar *name;
	gchar *path;

	if (identity_session <= 0)
		return xmms_user_path("xmms.m3u");
	name = g_strdup_printf("xmms.%d.m3u", identity_session);
	path = xmms_user_path(name);
	g_free(name);
	return path;
}
