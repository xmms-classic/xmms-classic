/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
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

#ifndef XMMS_TEST_SYNC_GATE_SUPPORT_H
#define XMMS_TEST_SYNC_GATE_SUPPORT_H

#include <glib.h>

#include "test-scale-seams-support.h"

gchar *sync_gate_payload(gboolean enlarged);
void install_sync_gate(const Fixture *f, const gchar *name, gchar **fifo_out);
gint open_sync_gate_writer(const gchar *fifo);
void write_sync_gate(gint fd, const gchar *payload);

#endif
