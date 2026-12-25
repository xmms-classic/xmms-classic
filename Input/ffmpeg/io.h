#ifndef XMMS_FFMPEG_IO_H
#define XMMS_FFMPEG_IO_H

#include "probe.h"

#include <libavformat/avio.h>

#define FF_IO_BUFFER 8192
#define FF_DEFAULT_PROBE_LIMIT (256 * 1024)

typedef struct
{
	FfCancel *cancel;
	gint64 remaining;
} FfIoBase;

int ff_input_open_io(AVIOContext *io, const FfPolicy *policy, FfCancel *cancel,
		     void (*io_free)(void *), FfInput **out);
int ff_local_open(const char *path, FfCancel *cancel, AVIOContext **io_out,
		  void (**free_out)(void *));

#endif
