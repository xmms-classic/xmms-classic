#ifndef XMMS_FFMPEG_TAGS_H
#define XMMS_FFMPEG_TAGS_H

#include "../input-tags.h"
#include <libavformat/avformat.h>

void ff_tags_read(AVFormatContext *format, AVStream *stream, InputTags *tags);
void ff_tags_clear(InputTags *tags);

#endif
