/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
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
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include "output_core_internal.h"

static void configure_fd(int fd)
{
	int flags = fcntl(fd, F_GETFL, 0);

	if (flags >= 0)
		fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	fcntl(fd, F_SETFD, FD_CLOEXEC);
}

void output_core_wake_init(output_core *core)
{
	int fds[2];

	core->wake_read = -1;
	core->wake_write = -1;
	if (pipe(fds) != 0)
		return;
	configure_fd(fds[0]);
	configure_fd(fds[1]);
	core->wake_read = fds[0];
	core->wake_write = fds[1];
}

void output_core_wake_close(output_core *core)
{
	if (core->wake_read >= 0)
		close(core->wake_read);
	if (core->wake_write >= 0)
		close(core->wake_write);
	core->wake_read = -1;
	core->wake_write = -1;
}

void output_core_wake(output_core *core)
{
	char byte = 1;

	if (!core || core->wake_write < 0)
		return;
	(void) write(core->wake_write, &byte, 1);
}

void output_core_set_notify(output_core *core, OutputCoreNotifyFunc notify,
			    void *ctx)
{
	if (!core)
		return;
	pthread_mutex_lock(&core->notify_lock);
	core->notify = notify;
	core->notify_ctx = ctx;
	pthread_mutex_unlock(&core->notify_lock);
}

void output_core_notify(output_core *core)
{
	if (!core)
		return;
	pthread_mutex_lock(&core->notify_lock);
	if (core->notify)
		core->notify(core->notify_ctx);
	pthread_mutex_unlock(&core->notify_lock);
}

void output_core_wake_drain(output_core *core)
{
	char buf[64];

	if (!core || core->wake_read < 0)
		return;
	while (read(core->wake_read, buf, sizeof buf) > 0)
		;
}

gboolean output_core_wait_event(output_core *core, gint timeout_us)
{
	struct pollfd pfd;
	int timeout_ms, rc;

	if (!core || core->wake_read < 0)
	{
		g_usleep(timeout_us > 0 ? timeout_us : PUMP_WAIT_US);
		return FALSE;
	}
	timeout_ms = timeout_us < 0 ? -1 : (timeout_us + 999) / 1000;
	pfd.fd = core->wake_read;
	pfd.events = POLLIN;
	pfd.revents = 0;
	do
		rc = poll(&pfd, 1, timeout_ms);
	while (rc < 0 && errno == EINTR);
	return rc > 0;
}

gboolean output_core_retry_pending(output_core *core)
{
	gboolean retry;

	pthread_mutex_lock(&core->state_lock);
	retry = core->busy_count > 0;
	pthread_mutex_unlock(&core->state_lock);
	return retry;
}

int output_core_wake_fd(output_core *core)
{
	return core ? core->wake_read : -1;
}
