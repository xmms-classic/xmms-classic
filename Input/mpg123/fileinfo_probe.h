#ifndef XMMS_MPG123_FILEINFO_PROBE_H
#define XMMS_MPG123_FILEINFO_PROBE_H

#include "mpg123.h"

typedef struct
{
	struct id3v1tag_t tag;
	gboolean id3_found;
	struct id3v2tag_t *id3v2;
	struct frame frame;
	gboolean frame_found;
	gboolean xing;
	xing_header_t xing_header;
	guint32 num_frames;
	glong filesize;
} Mpg123FileInfoResult;

struct id3v2tag_t *mpg123_file_info_get_id3v2(FILE *file);
Mpg123FileInfoResult *mpg123_file_info_probe(const char *filename,
					     gboolean disable_id3v2,
					     GCancellable *cancel);
void mpg123_file_info_result_free(gpointer data);

#endif
