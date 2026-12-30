#ifndef __VORBIS_H__
#define __VORBIS_H__

#include "xmms/playlist.h"
#include "xmms/playlist_notify.h"
#include "settings.h"

void vorbis_configure(void);

void vorbis_file_info_box(char *filename);

extern PlaybackIdentity vorbis_identity;

#endif
