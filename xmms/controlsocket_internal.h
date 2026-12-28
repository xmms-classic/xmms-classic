/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2003  Haavard Kvaalen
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
#ifndef CONTROLSOCKET_INTERNAL_H
#define CONTROLSOCKET_INTERNAL_H

#include "libxmms/ctrlproto.h"

typedef struct
{
	ClientPktHeader hdr;
	gpointer data;
	gint fd;
	gboolean v2;
	guint32 request_id;
	guint32 v2_command;
	gboolean rejected;
}
PacketNode;

/* Both run on the main thread while packet_list_mutex is held. */
void run_deferred_command(PacketNode *pkt);
gboolean ctrlsocket_run_packet(PacketNode *pkt);

#endif
