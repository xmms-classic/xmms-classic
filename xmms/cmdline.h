/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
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

#ifndef XMMS_CMDLINE_H
#define XMMS_CMDLINE_H

#include "xmms.h"

struct cmdlineopt {
	GList *filenames;
	int session;
	gboolean play, stop, pause, fwd, rew, play_pause;
	gboolean toggle_shuffle, toggle_repeat, toggle_advance;
	gboolean enqueue, queue, mainwin, remote, quit;
	gboolean show_all_windows, show_skinned_windows;
	char *shuffle, *repeat, *advance;
	char *previous_session_id;
};

void display_usage(void);
void parse_cmd_line(int argc, char **argv, struct cmdlineopt *opt);
void handle_cmd_line_options(struct cmdlineopt *opt, gboolean remote);


#endif /* XMMS_CMDLINE_H */
