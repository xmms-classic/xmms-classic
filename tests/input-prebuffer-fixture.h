#ifndef XMMS_INPUT_PREBUFFER_FIXTURE_H
#define XMMS_INPUT_PREBUFFER_FIXTURE_H

#include "input-harness.h"

typedef struct
{
	OutputPlugin *output;
	int (*open_audio)(AFormat, int, int);
	void (*write_audio)(void *, int);
	void (*flush)(int);
	int (*buffer_free)(void);
	int (*buffer_playing)(void);
	int threshold;
	gboolean prebuffering;
	gboolean remove_prebuffer;
} InputPrebuffer;

static InputPrebuffer *active_prebuffer;

static void prebuffer_reset(void)
{
	active_prebuffer->prebuffering = active_prebuffer->threshold > 0;
	active_prebuffer->remove_prebuffer = FALSE;
}

static int tracked_open_audio(AFormat format, int rate, int channels)
{
	int opened = active_prebuffer->open_audio(format, rate, channels);

	if (opened)
		prebuffer_reset();
	return opened;
}

static void tracked_write_audio(void *data, int size)
{
	active_prebuffer->remove_prebuffer = FALSE;
	active_prebuffer->write_audio(data, size);
}

static void tracked_flush(int time)
{
	active_prebuffer->flush(time);
	prebuffer_reset();
}

static int tracked_buffer_free(void)
{
	int space = active_prebuffer->buffer_free();

	if (active_prebuffer->threshold > 0 &&
	    active_prebuffer->prebuffering)
	{
		if (active_prebuffer->remove_prebuffer)
		{
			active_prebuffer->prebuffering = FALSE;
			active_prebuffer->remove_prebuffer = FALSE;
		}
		else
			active_prebuffer->remove_prebuffer = TRUE;
	}
	return space;
}

static int tracked_buffer_playing(void)
{
	int playing = active_prebuffer->buffer_playing();

	if (active_prebuffer->prebuffering)
		return TRUE;
	return playing;
}

static void input_prebuffer_install(InputPrebuffer *prebuffer,
				    OutputPlugin *output, int threshold)
{
	*prebuffer = (InputPrebuffer) {
		.output = output,
		.open_audio = output->open_audio,
		.write_audio = output->write_audio,
		.flush = output->flush,
		.buffer_free = output->buffer_free,
		.buffer_playing = output->buffer_playing,
		.threshold = threshold,
	};
	active_prebuffer = prebuffer;
	prebuffer_reset();
	output->open_audio = tracked_open_audio;
	output->write_audio = tracked_write_audio;
	output->flush = tracked_flush;
	output->buffer_free = tracked_buffer_free;
	output->buffer_playing = tracked_buffer_playing;
}

static void input_prebuffer_restore(InputPrebuffer *prebuffer)
{
	OutputPlugin *output = prebuffer->output;

	output->open_audio = prebuffer->open_audio;
	output->write_audio = prebuffer->write_audio;
	output->flush = prebuffer->flush;
	output->buffer_free = prebuffer->buffer_free;
	output->buffer_playing = prebuffer->buffer_playing;
	active_prebuffer = NULL;
}

#endif
