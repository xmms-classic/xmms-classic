#include <errno.h>
#include <poll.h>
#include "xmms/plugin.h"
#include "output_core_internal.h"

#define RING_BYTES 8192
#define CHUNK_BYTES 1024
#define WAIT_DEADLINE_US (3 * G_TIME_SPAN_SECOND)

static GMutex state_lock;
static GCond state_cond;
static output_core *core;
static int stride_bytes;
static int ready_bytes;
static int free_calls;
static int write_calls;
static int device_written_bytes;
static int close_calls;
static int flush_calls;
static int flush_time;
static int backpressure_calls;
static int notify_calls;
static int pause_writes;
static gboolean paused;
static XmmsOutputNotifyCallback notify_cb;
static gpointer notify_data;

static void state_broadcast_locked(void)
{
	g_cond_broadcast(&state_cond);
}

static void wait_counter_locked(int *counter, int target)
{
	gint64 deadline = g_get_monotonic_time() + WAIT_DEADLINE_US;

	while (*counter < target)
		if (!g_cond_wait_until(&state_cond, &state_lock, deadline))
			break;
	g_assert_cmpint(*counter, >=, target);
}

static int fixture_write_chunk(void *ctx, const char *buf, int len)
{
	int remaining;
	(void) ctx;
	(void) buf;
	g_mutex_lock(&state_lock);
	remaining = ready_bytes;
	if (remaining < len)
	{
		g_mutex_unlock(&state_lock);
		return OUTPUT_CORE_WRITE_BUSY;
	}
	ready_bytes -= len;
	device_written_bytes += len;
	state_broadcast_locked();
	g_mutex_unlock(&state_lock);
	return len;
}

static int fixture_device_used(void *ctx)
{
	(void) ctx;
	return 0;
}

static gboolean fixture_wait_writable(void *ctx, int timeout_us)
{
	struct pollfd pfd;
	int fd, rc;

	(void) ctx;
	(void) timeout_us;
	g_mutex_lock(&state_lock);
	if (ready_bytes >= CHUNK_BYTES)
	{
		g_mutex_unlock(&state_lock);
		return TRUE;
	}
	g_mutex_unlock(&state_lock);
	fd = output_core_wake_fd(core);
	if (fd < 0)
	{
		g_usleep(1000);
		g_mutex_lock(&state_lock);
		rc = ready_bytes >= CHUNK_BYTES;
		g_mutex_unlock(&state_lock);
		return rc;
	}
	pfd.fd = fd;
	pfd.events = POLLIN;
	pfd.revents = 0;
	do
		rc = poll(&pfd, 1, -1);
	while (rc < 0 && errno == EINTR);
	g_mutex_lock(&state_lock);
	rc = ready_bytes >= CHUNK_BYTES;
	g_mutex_unlock(&state_lock);
	return rc;
}

static const OutputCoreOps fixture_ops = {
	.write_chunk = fixture_write_chunk,
	.device_buffer_used = fixture_device_used,
	.wait_writable = fixture_wait_writable,
};

static OutputPlugin fixture_plugin = {
	.description = "notify fixture output",
	.open_audio = NULL,
};

static void fixture_notify_callback(gpointer data)
{
	XmmsOutputNotifyCallback cb;
	gpointer cb_data;

	(void) data;
	g_mutex_lock(&state_lock);
	notify_calls++;
	cb = notify_cb;
	cb_data = notify_data;
	state_broadcast_locked();
	g_mutex_unlock(&state_lock);
	if (cb)
		cb(cb_data);
}

static int fixture_open(AFormat fmt, int rate, int nch)
{
	OutputCoreFormat out;
	gint64 bps;

	if ((fmt != FMT_S16_NE && fmt != FMT_S16_LE) ||
	    nch < 1 || nch > 2 || rate <= 0)
		return 0;
	g_mutex_lock(&state_lock);
	stride_bytes = nch * 2;
	ready_bytes = 0;
	free_calls = 0;
	write_calls = 0;
	device_written_bytes = 0;
	close_calls = 0;
	flush_calls = 0;
	flush_time = -1;
	backpressure_calls = 0;
	notify_calls = 0;
	pause_writes = 0;
	paused = FALSE;
	notify_cb = NULL;
	notify_data = NULL;
	state_broadcast_locked();
	g_mutex_unlock(&state_lock);
	bps = (gint64) rate * nch * 2;
	output_core_format_set(&out, 0, rate, nch, (int) bps,
			       OUTPUT_SAMPLE_S16, fmt != FMT_S16_BE);
	if (!core)
		core = output_core_new(&fixture_ops, NULL);
	output_core_set_formats(core, &out, &out, &out);
	if (!output_core_start(core, RING_BYTES, 0, 0, CHUNK_BYTES,
			       FALSE, TRUE))
	{
		output_core_destroy(core);
		core = NULL;
		return 0;
	}
	output_core_set_prebuffer(core, FALSE);
	return 1;
}

static void fixture_write(void *ptr, int length)
{
	g_mutex_lock(&state_lock);
	write_calls++;
	if (paused)
		pause_writes++;
	state_broadcast_locked();
	g_mutex_unlock(&state_lock);
	if (core)
		output_core_write(core, ptr, length);
}

static void fixture_close(void)
{
	g_mutex_lock(&state_lock);
	close_calls++;
	state_broadcast_locked();
	g_mutex_unlock(&state_lock);
	if (!core)
		return;
	output_core_stop(core);
	output_core_destroy(core);
	core = NULL;
}

static void fixture_flush(int time)
{
	g_mutex_lock(&state_lock);
	flush_time = time;
	flush_calls++;
	state_broadcast_locked();
	g_mutex_unlock(&state_lock);
	if (core)
		output_core_flush(core, time, TRUE, TRUE, TRUE);
}

static void fixture_pause(short paused_arg)
{
	g_mutex_lock(&state_lock);
	paused = paused_arg;
	state_broadcast_locked();
	g_mutex_unlock(&state_lock);
	if (core)
		output_core_pause(core, paused_arg);
}

static int fixture_free(void)
{
	int space = core ? output_core_free(core) : 0;

	g_mutex_lock(&state_lock);
	free_calls++;
	if (space < stride_bytes)
		backpressure_calls++;
	state_broadcast_locked();
	g_mutex_unlock(&state_lock);
	return space;
}

static int fixture_playing(void)
{
	return core ? output_core_playing(core) : 0;
}

static int fixture_output_time(void)
{
	if (!core)
		return 0;
	if (output_core_failed(core))
		return -2;
	return output_core_output_time(core);
}

static int fixture_written_time(void)
{
	return core ? output_core_written_time(core) : 0;
}

static gboolean fixture_notify_register(OutputPlugin *plugin,
					XmmsOutputNotifyCallback cb,
					gpointer data)
{
	if (plugin != &fixture_plugin || !cb || !core)
		return FALSE;
	g_mutex_lock(&state_lock);
	notify_cb = cb;
	notify_data = data;
	g_mutex_unlock(&state_lock);
	output_core_set_notify(core, fixture_notify_callback, NULL);
	return TRUE;
}

static void fixture_notify_unregister(OutputPlugin *plugin,
				      XmmsOutputNotifyCallback cb,
				      gpointer data)
{
	(void) cb;
	(void) data;
	if (plugin != &fixture_plugin)
		return;
	g_mutex_lock(&state_lock);
	notify_cb = NULL;
	notify_data = NULL;
	g_mutex_unlock(&state_lock);
	if (core)
		output_core_set_notify(core, NULL, NULL);
}

static const XmmsOutputNotifyV1 fixture_notify = {
	.magic = XMMS_OUTPUT_NOTIFY_V1_MAGIC,
	.version = XMMS_OUTPUT_NOTIFY_V1_VERSION,
	.struct_size = sizeof (XmmsOutputNotifyV1),
	.plugin = &fixture_plugin,
	.register_wait = fixture_notify_register,
	.unregister_wait = fixture_notify_unregister,
};

OutputPlugin *get_oplugin_info(void)
{
	fixture_plugin.description = "notify fixture output";
	fixture_plugin.open_audio = fixture_open;
	fixture_plugin.write_audio = fixture_write;
	fixture_plugin.close_audio = fixture_close;
	fixture_plugin.flush = fixture_flush;
	fixture_plugin.pause = fixture_pause;
	fixture_plugin.buffer_free = fixture_free;
	fixture_plugin.buffer_playing = fixture_playing;
	fixture_plugin.output_time = fixture_output_time;
	fixture_plugin.written_time = fixture_written_time;
	return &fixture_plugin;
}

const XmmsOutputNotifyV1 *get_oplugin_notify_v1(OutputPlugin *plugin)
{
	if (plugin != &fixture_plugin)
		return NULL;
	return &fixture_notify;
}

int fixture_notify_output_free_calls(void)
{
	int calls;

	g_mutex_lock(&state_lock);
	calls = free_calls;
	g_mutex_unlock(&state_lock);
	return calls;
}

int fixture_notify_output_write_calls(void)
{
	int calls;

	g_mutex_lock(&state_lock);
	calls = write_calls;
	g_mutex_unlock(&state_lock);
	return calls;
}

int fixture_notify_output_close_calls(void)
{
	int calls;

	g_mutex_lock(&state_lock);
	calls = close_calls;
	g_mutex_unlock(&state_lock);
	return calls;
}

int fixture_notify_output_flush_calls(void)
{
	int calls;

	g_mutex_lock(&state_lock);
	calls = flush_calls;
	g_mutex_unlock(&state_lock);
	return calls;
}

int fixture_notify_output_flush_time(void)
{
	int time;

	g_mutex_lock(&state_lock);
	time = flush_time;
	g_mutex_unlock(&state_lock);
	return time;
}

void fixture_notify_output_allow(int bytes)
{
	output_core *current;

	g_mutex_lock(&state_lock);
	ready_bytes += bytes;
	current = core;
	state_broadcast_locked();
	g_mutex_unlock(&state_lock);
	if (current)
		output_core_wake(current);
}

void fixture_notify_output_fail(void)
{
	if (core)
		output_core_fail(core);
}

void fixture_notify_output_notify(void)
{
	if (core)
		output_core_notify(core);
}

void fixture_notify_output_wait_free_calls(int target)
{
	g_mutex_lock(&state_lock);
	wait_counter_locked(&free_calls, target);
	g_mutex_unlock(&state_lock);
}

void fixture_notify_output_wait_write_calls(int target)
{
	g_mutex_lock(&state_lock);
	wait_counter_locked(&write_calls, target);
	g_mutex_unlock(&state_lock);
}

void fixture_notify_output_wait_flush_calls(int target)
{
	g_mutex_lock(&state_lock);
	wait_counter_locked(&flush_calls, target);
	g_mutex_unlock(&state_lock);
}

void fixture_notify_output_wait_backpressure_calls(int target)
{
	g_mutex_lock(&state_lock);
	wait_counter_locked(&backpressure_calls, target);
	g_mutex_unlock(&state_lock);
}

void fixture_notify_output_wait_notify_calls(int target)
{
	g_mutex_lock(&state_lock);
	wait_counter_locked(&notify_calls, target);
	g_mutex_unlock(&state_lock);
}

void fixture_notify_output_wait_device_written(int target)
{
	g_mutex_lock(&state_lock);
	wait_counter_locked(&device_written_bytes, target);
	g_mutex_unlock(&state_lock);
}

int fixture_notify_output_backpressure_calls(void)
{
	int calls;

	g_mutex_lock(&state_lock);
	calls = backpressure_calls;
	g_mutex_unlock(&state_lock);
	return calls;
}

int fixture_notify_output_notify_calls(void)
{
	int calls;

	g_mutex_lock(&state_lock);
	calls = notify_calls;
	g_mutex_unlock(&state_lock);
	return calls;
}

int fixture_notify_output_pause_writes(void)
{
	int calls;

	g_mutex_lock(&state_lock);
	calls = pause_writes;
	g_mutex_unlock(&state_lock);
	return calls;
}

int fixture_notify_output_device_written_bytes(void)
{
	int bytes;

	g_mutex_lock(&state_lock);
	bytes = device_written_bytes;
	g_mutex_unlock(&state_lock);
	return bytes;
}
