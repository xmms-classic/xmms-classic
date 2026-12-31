#ifndef XMMS_FFAUDIO_ID3_FILEINFO_H
#define XMMS_FFAUDIO_ID3_FILEINFO_H

#include <glib.h>

gboolean id3_file_info_claim(const char *filename);
void id3_file_info_box(char *filename);

#endif
