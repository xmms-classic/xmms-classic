/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2004  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <stddef.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <string.h>
#include <math.h>
#include "xmmsctrl.h"
#include "ctrlproto.h"
#include "xmmsctrl_internal.h"

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif

/* The strict snap profile only admits abstract unix sockets named
 * snap.<instance>.** for the snap's own processes, so the snap launcher
 * exports XMMS_SOCKET_ABSTRACT=1 and every control-socket endpoint (the
 * player core, xmms-prefs, xmms-vis and wmxmms) goes through
 * xmms_ctrl_socket_address(). */
#define XMMS_CTRL_SNAP_NAME "xmms-classic"

gboolean xmms_ctrl_socket_is_abstract(void)
{
	const gchar *flag = g_getenv("XMMS_SOCKET_ABSTRACT");

	return flag != NULL && strcmp(flag, "0") != 0;
}

static gchar *ctrl_socket_abstract_name(int session)
{
	const gchar *instance = g_getenv("SNAP_INSTANCE_NAME");

	if (!instance || !*instance)
		instance = XMMS_CTRL_SNAP_NAME;
	return g_strdup_printf("snap.%s.xmms_%s.%d", instance,
			       g_get_user_name(), session);
}

/* Fills *addr for the session and returns the length to pass to
 * bind()/connect(), or 0 when the name does not fit sun_path. Without
 * XMMS_SOCKET_ABSTRACT this is the historical $TMPDIR/xmms_<user>.<session>
 * path at the full sockaddr_un length; abstract mode stores the name
 * behind a leading NUL and must never be unlink()ed. */
gsize xmms_ctrl_socket_address(gint session, struct sockaddr_un *addr)
{
	gchar *name;
	gsize length;

	memset(addr, 0, sizeof (*addr));
	addr->sun_family = AF_UNIX;
	if (!xmms_ctrl_socket_is_abstract())
	{
		g_snprintf(addr->sun_path, sizeof (addr->sun_path),
			   "%s/xmms_%s.%d", g_get_tmp_dir(),
			   g_get_user_name(), session);
		return sizeof (*addr);
	}
	name = ctrl_socket_abstract_name(session);
	length = strlen(name);
	if (length + 2 > sizeof (addr->sun_path))
	{
		g_free(name);
		return 0;
	}
	memcpy(addr->sun_path + 1, name, length + 1);
	g_free(name);
	return offsetof(struct sockaddr_un, sun_path) + 1 + length;
}

static int connect_session(int session, int timeout_ms)
{
	int fd;
	uid_t stored_uid, euid;
	struct sockaddr_un saddr;
	gsize saddr_length;

	if ((fd = socket(AF_UNIX, SOCK_STREAM, 0)) == -1)
		return -1;
	stored_uid = getuid();
	euid = geteuid();
	setuid(euid);
	saddr_length = xmms_ctrl_socket_address(session, &saddr);
	setreuid(stored_uid, euid);
	if (saddr_length == 0)
	{
		close(fd);
		return -1;
	}
	if (timeout_ms < 0)
	{
		if (connect(fd, (struct sockaddr *) &saddr, saddr_length) != -1)
			return fd;
	}
	else
	{
		int flags = fcntl(fd, F_GETFL, 0);
		struct pollfd pfd = { fd, POLLOUT, 0 };
		int result;

		if (flags < 0)
		{
			close(fd);
			return -1;
		}
		if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0)
		{
			close(fd);
			return -1;
		}
		if (connect(fd, (struct sockaddr *) &saddr, saddr_length) == 0)
		{
			if (fcntl(fd, F_SETFL, flags) < 0)
			{
				close(fd);
				return -1;
			}
			return fd;
		}
		if (errno == EINPROGRESS)
		{
			do
			{
				result = poll(&pfd, 1, timeout_ms);
			}
			while (result < 0 && errno == EINTR);
			if (result > 0)
			{
				int error = 0;
				socklen_t length = sizeof (error);

				if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error,
					       &length) == 0 && error == 0)
				{
					if (fcntl(fd, F_SETFL, flags) < 0)
					{
						close(fd);
						return -1;
					}
					return fd;
				}
			}
		}
	}
	close(fd);
	return -1;
}

int xmms_connect_to_session(int session)
{
	return connect_session(session, -1);
}

int xmms_connect_to_session_timeout(int session, int timeout_ms)
{
	return connect_session(session, timeout_ms);
}

void xmms_remote_playlist(int session, char ** list, int num, gboolean enqueue)
{
	char *data, *ptr;
	int data_length;
	guint32 len;
	int i;

	g_return_if_fail(list != NULL);
	g_return_if_fail(num > 0);

	if (!enqueue)
		xmms_remote_playlist_clear(session);

	for (i = 0, data_length = 0; i < num; i++)
		data_length += (((strlen(list[i]) + 1) + 3) / 4) * 4 + 4;

	data_length += 4;
	data = g_malloc(data_length);
	for (i = 0, ptr = data; i < num; i++)
	{
		len = strlen(list[i]) + 1;
		*((guint32 *) ptr) = len;
		ptr += 4;
		memcpy(ptr, list[i], len);
		ptr += ((len + 3) / 4) * 4;
	}
	*((guint32 *) ptr) = 0;
	xmms_ctrl_client_request(session, CMD_PLAYLIST_ADD, data, data_length,
				 NULL, NULL);
	g_free(data);

	if (!enqueue)
		xmms_remote_play(session);
}

int xmms_remote_get_version(int session)
{
	return xmms_ctrl_client_get_gint(session, CMD_GET_VERSION);
}

void xmms_remote_playlist_add(int session, GList * list)
{
	char **str_list;
	GList *node;
	int i, num;

	g_return_if_fail(list != NULL);

	num = g_list_length(list);
	str_list = g_malloc0(num * sizeof (char *));
	for (i = 0, node = list; i < num && node; i++, node = g_list_next(node))
		str_list[i] = node->data;

	xmms_remote_playlist(session, str_list, num, TRUE);
	g_free(str_list);
}

void xmms_remote_get_volume(int session, int * vl, int * vr)
{
	gpointer data = NULL;

	if (!xmms_ctrl_client_request(session, CMD_GET_VOLUME, NULL, 0, &data, NULL) || !data)
		return;
	*vl = ((guint32 *) data)[0];
	*vr = ((guint32 *) data)[1];
	g_free(data);
}

int xmms_remote_get_main_volume(int session)
{
	gint vl, vr;

	xmms_remote_get_volume(session, &vl, &vr);

	return MAX(vl, vr);
}

int xmms_remote_get_balance(int session)
{
	return xmms_ctrl_client_get_gint(session, CMD_GET_BALANCE);
}

void xmms_remote_set_volume(int session, int vl, int vr)
{
	guint32 v[2];

	vl = CLAMP(vl, 0, 100);
	vr = CLAMP(vr, 0, 100);

	v[0] = vl;
	v[1] = vr;
	xmms_ctrl_client_request(session, CMD_SET_VOLUME, v, sizeof (v), NULL, NULL);
}

void xmms_remote_set_main_volume(int session, int v)
{
	int b, vl, vr;

	b = xmms_remote_get_balance(session);

	v = CLAMP(v, 0, 100);

	if (b < 0)
	{
		vl = v;
		vr = rint((v * (100 + b)) / 100.0);
	}
	else if (b > 0)
	{
		vl = rint((v * (100 - b)) / 100.0);
		vr = v;
	}
	else
		vl = vr = v;
	xmms_remote_set_volume(session, vl, vr);
}

void xmms_remote_set_balance(int session, int b)
{
	int v, vl, vr;

	b = CLAMP(b, -100, 100);

	v = xmms_remote_get_main_volume(session);

	if (b < 0)
	{
		vl = v;
		vr = (v * (100 + b)) / 100;
	}
	else if (b > 0)
	{
		vl = (v * (100 - b)) / 100;
		vr = v;
	}
	else
		vl = vr = v;
	xmms_remote_set_volume(session, vl, vr);
}

char *xmms_remote_get_skin(int session)
{
	return xmms_ctrl_client_get_string(session, CMD_GET_SKIN);
}

void xmms_remote_set_skin(int session, char * skinfile)
{
	xmms_ctrl_client_send_string(session, CMD_SET_SKIN, skinfile);
}

char *xmms_remote_get_playlist_file(int session, int pos)
{
	return xmms_ctrl_client_get_string_pos(session, CMD_GET_PLAYLIST_FILE, pos);
}

char *xmms_remote_get_playlist_title(int session, int pos)
{
	return xmms_ctrl_client_get_string_pos(session, CMD_GET_PLAYLIST_TITLE, pos);
}

int xmms_remote_get_playlist_time(int session, int pos)
{
	guint32 p = pos;
	gpointer data = NULL;
	int ret = 0;

	if (xmms_ctrl_client_request(session, CMD_GET_PLAYLIST_TIME, &p, sizeof (p), &data, NULL) && data)
	{
		ret = *((gint *) data);
		g_free(data);
	}
	return ret;
}

void xmms_remote_get_info(int session, int * rate, int * freq, int * nch)
{
	gpointer data = NULL;

	if (!xmms_ctrl_client_request(session, CMD_GET_INFO, NULL, 0, &data, NULL) || !data)
		return;
	*rate = ((guint32 *) data)[0];
	*freq = ((guint32 *) data)[1];
	*nch = ((guint32 *) data)[2];
	g_free(data);
}
