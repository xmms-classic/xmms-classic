#ifndef XMMS_FFMPEG_INPUT_H
#define XMMS_FFMPEG_INPUT_H

#include <glib.h>
#include <libavformat/avformat.h>

/* See README.md for lifetime and threading rules. */
typedef struct
{
	gint requested;
} FfCancel;

static inline void ff_cancel_request(FfCancel *cancel)
{
	g_atomic_int_set(&cancel->requested, 1);
}

static inline int ff_interrupted(void *opaque)
{
	FfCancel *cancel = opaque;

	return cancel && g_atomic_int_get(&cancel->requested);
}

void ff_log_init(void);

#endif
