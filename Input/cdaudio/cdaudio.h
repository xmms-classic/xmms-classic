/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2002  Haavard Kvaalen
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
#ifndef CDAUDIO_H
#define CDAUDIO_H

#include "config.h"

#include <sys/types.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>

#include <glib.h>
#include <gtk/gtk.h>
#include "xmms/plugin.h"
#include "libxmms/configfile.h"

#include "cdinfo.h"

#ifndef CD_FRAMES
#define CD_FRAMES 75
#endif

#ifdef HAVE_LINUX_CDROM_H
#include <linux/cdrom.h>
#endif

#ifndef CD_FRAMESIZE_RAW
# define CD_FRAMESIZE_RAW 2352
#endif

#define CDDA_DAE_FRAMES 8

int read_audio_data(int fd, int pos, int num, void *buf);


#define CDOPENFLAGS (O_RDONLY | O_NONBLOCK)


#define CDDB_DEFAULT_SERVER "freedb.freedb.org"

struct driveinfo {
	char *device, *directory;
	int mixer;
	gboolean valid;
	int dae;
};

typedef struct
{
	GList *drives;

	char *cddb_server;
	int cddb_protocol_level;
	gboolean use_cddb;

	char *cdin_server;
	gboolean use_cdin;

	gboolean title_override;
	char *name_format;
}
CDDAConfig;

struct cdda_msf
{
	guint8 minute;
	guint8 second;
	guint8 frame;
	struct {
		guint data_track : 1;
	} flags;
};

#define LBA(msf) ((msf.minute * 60 + msf.second) * 75 + msf.frame)

#define CDDA_MSF_OFFSET 150

typedef struct
{
	guint8 first_track, last_track;
	struct cdda_msf leadout;
	struct cdda_msf track[100];
} cdda_disc_toc_t;

extern CDDAConfig cdda_cfg;

enum {
	CDDA_MIXER_NONE,
	CDDA_MIXER_DRIVE,
};

enum {
	CDDA_READ_ANALOG,
	CDDA_READ_DAE,
};

void cdda_configure(void);
gboolean cdda_get_toc(cdda_disc_toc_t *info, const char *device);
guint32 cdda_cddb_compute_discid(cdda_disc_toc_t *info);
void cdda_cddb_get_info(cdda_disc_toc_t *toc, cdinfo_t *info);
void cdda_cdindex_get_idx(cdda_disc_toc_t *toc, cdinfo_t *cdinfo);
struct driveinfo* cdda_find_drive(char *filename);


void cdda_cddb_show_server_dialog(GtkWidget *w, gpointer data);
void cdda_cddb_set_server(const char *new_server);
void cddb_quit(void);

#endif
