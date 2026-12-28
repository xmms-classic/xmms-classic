#ifndef XMMS_INPUT_FILE_INFO_H
#define XMMS_INPUT_FILE_INFO_H

#include <gio/gio.h>
#include <glib.h>
#include "input-tags.h"

typedef struct
{
	const InputTags *tags;
	gint64 duration_ms, bitrate_bps;
	int sample_rate, channels;
} CodecFileInfo;

typedef gpointer (*CodecFileInfoProbe)(gpointer data, GCancellable *cancel);
typedef void (*CodecFileInfoApply)(gpointer result, CodecFileInfo *info);
typedef void (*CodecFileInfoResultFree)(gpointer result);

void codec_file_info_box(const char *filename, const CodecFileInfo *info);
void codec_file_info_box_async(const char *filename,
			       CodecFileInfoProbe probe, gpointer data,
			       GDestroyNotify data_free,
			       CodecFileInfoApply apply,
			       CodecFileInfoResultFree result_free,
			       const CodecFileInfo *pending);

#endif
