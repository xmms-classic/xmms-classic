/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef XMMS_TEST_CTRLPROTO_SUPPORT_H
#define XMMS_TEST_CTRLPROTO_SUPPORT_H

#include <sys/socket.h>
#include <unistd.h>
#include <glib.h>

static inline void ctrlproto_open_pair(gint sv[2])
{
	gint rc = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);

	g_assert_cmpint(rc, ==, 0);
}

static inline void ctrlproto_close_pair(gint sv[2])
{
	close(sv[0]);
	close(sv[1]);
}

#endif
