#include <poll.h>
#include "glib.h"
#include "../Output/core/output_core.h"
#include "../xmms/plugin.h"

extern int output_core_wake_fd(output_core *core)
	__attribute__((weak));

#define PERIOD_MS 50
#define DEVICE_MS 200

static output_core *core;
static OutputPlugin sink_plugin;
static gint64 epoch;
static gint64 bps;
static int period_bytes;
static int device_bytes;
static int written_bytes;

static int sink_used(void)
{
	gint64 elapsed = g_get_monotonic_time() - epoch;
	gint64 drained = elapsed * bps / 1000000;
	int used;

	if (drained < 0)
		drained = 0;
	if (drained > written_bytes)
		drained = written_bytes;
	used = written_bytes - (int)drained;
	return used;
}

static int core_write_chunk(void *ctx, const char *buf, int len)
{
	int room = device_bytes - sink_used();
	int accepted = MIN(len, room);
	(void) ctx;
	(void) buf;
	if (accepted <= 0)
		return OUTPUT_CORE_WRITE_BUSY;
	written_bytes += accepted;
	return accepted;
}

static int core_device_used(void *ctx)
{
	(void) ctx;
	return sink_used();
}

static gboolean core_wait_writable(void *ctx, int timeout_us)
{
	int room = device_bytes - sink_used();
	gint64 need, wait_us;
	(void) ctx;

	if (room >= period_bytes)
		return TRUE;
	need = period_bytes - room;
	wait_us = (need * 1000000 + bps - 1) / bps;
	if (wait_us < 1000)
		wait_us = 1000;
	if (timeout_us >= 0)
	{
		gint64 slept = MIN((gint64) timeout_us, wait_us);
		g_usleep((gulong) slept);
		return slept >= wait_us;
	}
	if (output_core_wake_fd)
	{
		int fd = output_core_wake_fd(core);
		struct pollfd pfd = { .fd = fd, .events = POLLIN };
		int rc;
		if (fd >= 0)
		{
			rc = poll(&pfd, 1, (int) ((wait_us + 999) / 1000));
			return rc == 0;
		}
	}
	g_usleep((gulong) wait_us);
	return TRUE;
}

static void core_flush_begin(void *ctx)
{
	(void) ctx;
	epoch = g_get_monotonic_time();
	written_bytes = 0;
}

static const OutputCoreOps sink_ops = {
	.write_chunk = core_write_chunk,
	.device_buffer_used = core_device_used,
	.wait_writable = core_wait_writable,
	.flush_begin = core_flush_begin,
};

static int sink_open(AFormat fmt, int rate, int channels)
{
	OutputCoreFormat out;
	int sample_bits = 16;

	if ((fmt != FMT_S16_NE && fmt != FMT_S16_LE && fmt != FMT_S16_BE) ||
	    channels < 1 || channels > 2)
		return 0;
	bps = (gint64) rate * channels * sample_bits / 8;
	period_bytes = (int) (bps * PERIOD_MS / 1000);
	device_bytes = (int) (bps * DEVICE_MS / 1000);
	epoch = g_get_monotonic_time();
	written_bytes = 0;
	output_core_format_set(&out, 0, rate, channels, (int) bps,
			       OUTPUT_SAMPLE_S16, fmt != FMT_S16_BE);
	if (!core)
		core = output_core_new(&sink_ops, NULL);
	output_core_set_formats(core, &out, &out, &out);
	if (!output_core_start(core, (int) (bps * 3), 0, 0, period_bytes,
			       FALSE, TRUE))
	{
		output_core_destroy(core);
		core = NULL;
		return 0;
	}
	return 1;
}

static void sink_write(void *ptr, int length)
{
	output_core_write(core, ptr, length);
}

static void sink_close(void)
{
	if (!core)
		return;
	output_core_stop(core);
	output_core_destroy(core);
	core = NULL;
}

static void sink_flush(int time)
{
	if (core)
		output_core_flush(core, time, FALSE, TRUE, TRUE);
}

static void sink_pause(short paused)
{
	if (core)
		output_core_pause(core, paused);
}

static int sink_free(void)
{
	return core ? output_core_free(core) : 0;
}

static int sink_playing(void)
{
	return core ? output_core_playing(core) : 0;
}

static int sink_output_time(void)
{
	return core ? output_core_output_time(core) : 0;
}

static int sink_written_time(void)
{
	return core ? output_core_written_time(core) : 0;
}

static gboolean sink_notify_register(OutputPlugin *plugin,
				     XmmsOutputNotifyCallback callback,
				     gpointer data)
{
	if (plugin != &sink_plugin || !callback || !core)
		return FALSE;
	output_core_set_notify(core, callback, data);
	return TRUE;
}

static void sink_notify_unregister(OutputPlugin *plugin,
				   XmmsOutputNotifyCallback callback,
				   gpointer data)
{
	(void) callback;
	(void) data;
	if (plugin == &sink_plugin && core)
		output_core_set_notify(core, NULL, NULL);
}

static const XmmsOutputNotifyV1 sink_notify = {
	.magic = XMMS_OUTPUT_NOTIFY_V1_MAGIC,
	.version = XMMS_OUTPUT_NOTIFY_V1_VERSION,
	.struct_size = sizeof (XmmsOutputNotifyV1),
	.plugin = &sink_plugin,
	.register_wait = sink_notify_register,
	.unregister_wait = sink_notify_unregister,
};

OutputPlugin *get_oplugin_info(void)
{
	sink_plugin = (OutputPlugin) {
		.description = "Output core paced discard sink",
		.open_audio = sink_open,
		.write_audio = sink_write,
		.close_audio = sink_close,
		.flush = sink_flush,
		.pause = sink_pause,
		.buffer_free = sink_free,
		.buffer_playing = sink_playing,
		.output_time = sink_output_time,
		.written_time = sink_written_time,
	};

	return &sink_plugin;
}

const XmmsOutputNotifyV1 *get_oplugin_notify_v1(OutputPlugin *plugin)
{
	if (plugin != &sink_plugin)
		return NULL;
	return &sink_notify;
}
