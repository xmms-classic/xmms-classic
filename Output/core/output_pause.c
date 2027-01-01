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
#include "output_core_internal.h"

void output_core_pause(output_core *core, short p)
{
	pthread_mutex_lock(&core->pause_lock);
	if (!core->realtime)
	{
		if (p == TRUE)
			core->do_pause = TRUE;
		else
			core->unpause = TRUE;
	}
	else
		core->paused = p;
	pthread_mutex_unlock(&core->pause_lock);
	output_core_wake(core);
	output_core_notify(core);
}

gboolean output_core_pause_tick(output_core *core)
{
	gboolean do_pause = FALSE;
	gboolean unpause = FALSE;

	pthread_mutex_lock(&core->pause_lock);
	if (core->do_pause && !core->paused)
	{
		core->do_pause = FALSE;
		core->paused = TRUE;
		do_pause = TRUE;
	}
	else if (core->unpause && core->paused)
		unpause = TRUE;
	pthread_mutex_unlock(&core->pause_lock);

	if (do_pause)
	{
		if (core->ops->pause_begin)
			core->ops->pause_begin(core->ctx);
		output_core_notify(core);
		return TRUE;
	}
	if (unpause)
	{
		if (core->ops->unpause)
			core->ops->unpause(core->ctx);
		pthread_mutex_lock(&core->pause_lock);
		core->paused = FALSE;
		core->unpause = FALSE;
		pthread_mutex_unlock(&core->pause_lock);
		output_core_notify(core);
		return TRUE;
	}

	return FALSE;
}

gboolean output_core_unpause_pending(output_core *core)
{
	gboolean pending;

	if (!core)
		return FALSE;
	pthread_mutex_lock(&core->pause_lock);
	pending = core->paused && core->unpause;
	pthread_mutex_unlock(&core->pause_lock);
	return pending;
}

gboolean output_core_is_paused(output_core *core)
{
	gboolean paused;

	pthread_mutex_lock(&core->pause_lock);
	paused = core->paused;
	pthread_mutex_unlock(&core->pause_lock);
	return paused;
}
