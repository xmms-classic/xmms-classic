/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libxmms/ctrlproto.h"
#include "../libxmms/xmmsctrl.h"
#include "../libxmms/xmmsctrl_internal.h"

static GByteArray *config_payload(const gchar *section, const gchar *key,
				  const gchar *value)
{
	GByteArray *payload = g_byte_array_new();

	g_byte_array_append(payload, (const guint8 *) section,
			    strlen(section) + 1);
	g_byte_array_append(payload, (const guint8 *) key, strlen(key) + 1);
	if (value)
		g_byte_array_append(payload, (const guint8 *) value,
				    strlen(value) + 1);
	return payload;
}

static int config_get(gint session, const gchar *section, const gchar *key)
{
	GByteArray *payload = config_payload(section, key, NULL);
	gpointer reply = NULL;
	guint32 length = 0;
	int result = 1;

	if (xmms_ctrl_client_request(session, CMD_CONFIG_GET, payload->data,
				      payload->len, &reply, &length) &&
	    reply && length > sizeof (XmmsCtrlConfigReply) &&
	    ((XmmsCtrlConfigReply *) reply)->found)
	{
		printf("%s\n", (const gchar *) reply +
		       sizeof (XmmsCtrlConfigReply));
		result = 0;
	}
	g_free(reply);
	g_byte_array_free(payload, TRUE);
	return result;
}

static int config_set(gint session, const gchar *section, const gchar *key,
		      const gchar *value)
{
	GByteArray *payload = config_payload(section, key, value);
	gpointer reply = NULL;
	guint32 length = 0;
	int result = 1;

	if (xmms_ctrl_client_request(session, CMD_CONFIG_SET, payload->data,
				      payload->len, &reply, &length) &&
	    reply && length == sizeof (XmmsCtrlStatus) &&
	    ((XmmsCtrlStatus *) reply)->ok)
		result = 0;
	g_free(reply);
	g_byte_array_free(payload, TRUE);
	return result;
}

static int playlist_set(gint session, char **files, int count)
{
	GPtrArray *list = g_ptr_array_new();
	char **argv_list;
	int i;
	int result = 1;

	if (count <= 0 || !xmms_remote_is_running(session))
		return 1;
	for (i = 0; i < count; i++)
		g_ptr_array_add(list, files[i]);
	argv_list = g_new0(char *, count + 1);
	for (i = 0; i < count; i++)
		argv_list[i] = g_ptr_array_index(list, i);
	xmms_remote_playlist_clear(session);
	xmms_remote_playlist(session, argv_list, count, TRUE);
	if (xmms_remote_get_playlist_length(session) == count)
		result = 0;
	g_free(argv_list);
	g_ptr_array_free(list, TRUE);
	return result;
}

int main(int argc, char **argv)
{
	gint session = 0;
	int argi = 1;
	const gchar *cmd;

	if (argi < argc && strcmp(argv[argi], "--session") == 0)
	{
		if (argi + 1 >= argc)
			return 2;
		session = atoi(argv[argi + 1]);
		argi += 2;
	}
	if (argi >= argc)
		return 2;
	cmd = argv[argi++];
	if (strcmp(cmd, "is-running") == 0)
		return xmms_remote_is_running(session) ? 0 : 1;
	if (strcmp(cmd, "is-playing") == 0)
		return xmms_remote_is_running(session) &&
		       xmms_remote_is_playing(session) ? 0 : 1;
	if (strcmp(cmd, "quit") == 0)
	{
		if (!xmms_remote_is_running(session))
			return 1;
		xmms_remote_quit(session);
		return 0;
	}
	if (strcmp(cmd, "play") == 0)
	{
		if (!xmms_remote_is_running(session))
			return 1;
		xmms_remote_play(session);
		return 0;
	}
	if (strcmp(cmd, "stop") == 0)
	{
		if (!xmms_remote_is_running(session))
			return 1;
		xmms_remote_stop(session);
		return 0;
	}
	if (strcmp(cmd, "playlist-length") == 0)
	{
		if (!xmms_remote_is_running(session))
			return 1;
		printf("%d\n", xmms_remote_get_playlist_length(session));
		return 0;
	}
	if (strcmp(cmd, "playlist-file") == 0 && argi + 1 == argc)
	{
		gchar *file;

		if (!xmms_remote_is_running(session))
			return 1;
		file = xmms_remote_get_playlist_file(session, atoi(argv[argi]));
		if (!file)
			return 1;
		printf("%s\n", file);
		g_free(file);
		return 0;
	}
	if (strcmp(cmd, "playlist-set") == 0 && argi < argc)
		return playlist_set(session, argv + argi, argc - argi);
	if (strcmp(cmd, "config-get") == 0 && argi + 2 == argc)
		return config_get(session, argv[argi], argv[argi + 1]);
	if (strcmp(cmd, "config-set") == 0 && argi + 3 == argc)
		return config_set(session, argv[argi], argv[argi + 1],
				  argv[argi + 2]);
	return 2;
}
