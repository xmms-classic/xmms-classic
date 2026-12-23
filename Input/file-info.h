#ifndef XMMS_INPUT_FILE_INFO_H
#define XMMS_INPUT_FILE_INFO_H

#include <glib.h>
#include "input-tags.h"

typedef struct
{
	const InputTags *tags;
	gint64 duration_ms, bitrate_bps;
	int sample_rate, channels;
} CodecFileInfo;

void codec_file_info_box(const char *filename, const CodecFileInfo *info);

#endif
