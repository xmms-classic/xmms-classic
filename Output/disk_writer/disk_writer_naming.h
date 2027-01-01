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

#ifndef XMMS_DISK_WRITER_NAMING_H
#define XMMS_DISK_WRITER_NAMING_H

#include <glib.h>
#include <stdio.h>

gboolean disk_writer_naming_needs_title(const gchar *filename,
					gboolean use_suffix);

gchar *disk_writer_naming_build_path(const gchar *output_dir,
				     const gchar *filename,
				     const gchar *title,
				     gint pos,
				     gboolean use_suffix);

gchar *disk_writer_naming_indexed_path(const gchar *path, guint index);

FILE *disk_writer_naming_open_exclusive(const gchar *path,
					gchar **opened_path);

#endif
