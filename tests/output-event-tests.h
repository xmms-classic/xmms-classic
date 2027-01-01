#ifndef OUTPUT_EVENT_TESTS_H
#define OUTPUT_EVENT_TESTS_H

#include <errno.h>
#include <poll.h>

typedef struct
{
	int calls;
	int last_timeout;
} IndefiniteWait;

static int indefinite_write(void *ctx, const char *buf, int len)
{
	(void) ctx;
	(void) buf;
	return len;
}

static gboolean indefinite_wait(void *ctx, int timeout_us)
{
	IndefiniteWait *wait = ctx;

	wait->calls++;
	wait->last_timeout = timeout_us;
	return TRUE;
}

static const OutputCoreOps indefinite_ops = {
	.write_chunk = indefinite_write,
	.wait_writable = indefinite_wait,
};

static void test_wait_writable_indefinite(void)
{
	IndefiniteWait wait = { 0 };
	OutputCoreFormat fmt = fmt16(44100, 2);
	output_core *core = output_core_new(&indefinite_ops, &wait);
	char data[64] = { 0 };

	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 64, FALSE, FALSE));
	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(wait.calls, ==, 1);
	g_assert_cmpint(wait.last_timeout, ==, OUTPUT_CORE_WAIT_FOREVER);
	g_assert_false(output_core_pump_once(core));
	output_core_stop(core);
	output_core_destroy(core);
}

typedef struct
{
	output_core *core;
	int wait_calls;
	int wait_returned;
	int pause_calls;
	int unpause_calls;
	int flush_calls;
	int reopen_calls;
	int last_timeout;
	gboolean hold;
	OutputCoreFormat effect_format;
} EventWaitSink;

static gboolean event_wait_writable(void *ctx, int timeout_us)
{
	EventWaitSink *sink = ctx;
	struct pollfd pfd;
	int rc;

	g_atomic_int_set(&sink->last_timeout, timeout_us);
	g_atomic_int_inc(&sink->wait_calls);
	if (!sink->hold)
		return TRUE;
	pfd.fd = output_core_wake_fd(sink->core);
	pfd.events = POLLIN;
	pfd.revents = 0;
	if (pfd.fd < 0)
		return FALSE;
	do
		rc = poll(&pfd, 1, -1);
	while (rc < 0 && errno == EINTR);
	g_atomic_int_inc(&sink->wait_returned);
	return FALSE;
}

static int event_write_chunk(void *ctx, const char *buf, int len)
{
	(void) ctx;
	(void) buf;
	return len;
}

static void event_pause_begin(void *ctx)
{
	g_atomic_int_inc(&((EventWaitSink *) ctx)->pause_calls);
}

static void event_unpause(void *ctx)
{
	g_atomic_int_inc(&((EventWaitSink *) ctx)->unpause_calls);
}

static void event_flush_begin(void *ctx)
{
	g_atomic_int_inc(&((EventWaitSink *) ctx)->flush_calls);
}

static gboolean event_reopen(void *ctx)
{
	g_atomic_int_inc(&((EventWaitSink *) ctx)->reopen_calls);
	return TRUE;
}

static const OutputCoreOps event_ops = {
	.write_chunk = event_write_chunk,
	.wait_writable = event_wait_writable,
	.reopen = event_reopen,
	.pause_begin = event_pause_begin,
	.unpause = event_unpause,
	.flush_begin = event_flush_begin,
};

static void event_get_format(void *ctx, OutputCoreFormat *fmt)
{
	*fmt = ((EventWaitSink *) ctx)->effect_format;
}

static const OutputCoreEffectOps event_effects = {
	.get_format = event_get_format,
};

static gboolean event_wait_for(gint *value, gint target)
{
	gint64 deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		if (g_atomic_int_get(value) >= target)
			return TRUE;
		g_usleep(1000);
	}
	return FALSE;
}

static void test_event_wait_controls_body(void)
{
	EventWaitSink sink = { 0 };
	OutputCoreFormat fmt = fmt16(44100, 2);
	char data[64] = { 0 };
	output_core *core;
	gint last_timeout;

	sink.effect_format = fmt;
	sink.hold = TRUE;
	core = output_core_new(&event_ops, &sink);
	sink.core = core;
	output_core_set_effects(core, &event_effects, &sink);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 64, FALSE, TRUE));
	output_core_set_prebuffer(core, FALSE);
	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(event_wait_for(&sink.wait_calls, 1));
	last_timeout = g_atomic_int_get(&sink.last_timeout);
	g_assert_cmpint(last_timeout, ==, OUTPUT_CORE_WAIT_FOREVER);

	output_core_pause(core, TRUE);
	g_assert_true(event_wait_for(&sink.pause_calls, 1));
	g_assert_true(output_core_is_paused(core));

	output_core_pause(core, FALSE);
	g_assert_true(event_wait_for(&sink.unpause_calls, 1));
	g_assert_true(event_wait_for(&sink.wait_calls, 2));

	output_core_flush(core, 1000, TRUE, TRUE, TRUE);
	{
		gint flush_calls = g_atomic_int_get(&sink.flush_calls);

		g_assert_cmpint(flush_calls, ==, 1);
	}
	g_assert_false(output_core_flush_pending(core));

	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(event_wait_for(&sink.wait_calls, 3));
	{
		gint returned = g_atomic_int_get(&sink.wait_returned);

		sink.effect_format = fmt16(22050, 2);
		g_assert_true(output_core_write(core, data, sizeof data));
		{
			gint reopen_calls = g_atomic_int_get(&sink.reopen_calls);

			g_assert_cmpint(reopen_calls, ==, 1);
		}
		g_assert_true(event_wait_for(&sink.wait_returned,
					     returned + 1));
	}

	output_core_stop(core);
	output_core_destroy(core);
}

static void test_event_wait_controls(void)
{
	if (!g_test_subprocess())
	{
		g_test_trap_subprocess(NULL, 2 * G_TIME_SPAN_SECOND, 0);
		g_test_trap_assert_passed();
		return;
	}

	test_event_wait_controls_body();
}

#
typedef struct
{
	gint written;
} PrebufferSink;

static int prebuffer_write_chunk(void *ctx, const char *buf, int len)
{
	(void) buf;
	g_atomic_int_add(&((PrebufferSink *) ctx)->written, len);
	return len;
}

static gboolean prebuffer_wait_writable(void *ctx, int timeout_us)
{
	(void) ctx;
	(void) timeout_us;
	return TRUE;
}

static const OutputCoreOps prebuffer_ops = {
	.write_chunk = prebuffer_write_chunk,
	.wait_writable = prebuffer_wait_writable,
};

static gint wait_probe_calls;

static void wait_probe_cb(void)
{
	g_atomic_int_inc(&wait_probe_calls);
}

/* A short track below the prebuffer threshold waits for buffer_free() to
   release the prebuffer. The release must wake the parked worker so the
   queued bytes drain instead of stalling after EOF. */
static void test_prebuffer_release_wakes_worker_body(void)
{
	PrebufferSink sink = { 0 };
	OutputCoreFormat fmt = fmt16(44100, 2);
	output_core *core = output_core_new(&prebuffer_ops, &sink);
	char data[2048] = { 0 };

	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_atomic_int_set(&wait_probe_calls, 0);
	output_core_wait_probe = wait_probe_cb;
	g_assert_true(output_core_start(core, 16384, 8192, 0, 1024, FALSE,
					TRUE));
	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(event_wait_for(&wait_probe_calls, 1));
	output_core_free(core);
	output_core_free(core);
	g_assert_true(event_wait_for(&sink.written, (gint) sizeof data));
	output_core_stop(core);
	output_core_wait_probe = NULL;
	output_core_destroy(core);
}

static void test_prebuffer_release_wakes_worker(void)
{
	if (!g_test_subprocess())
	{
		g_test_trap_subprocess(NULL, 4 * G_TIME_SPAN_SECOND, 0);
		g_test_trap_assert_passed();
		return;
	}

	test_prebuffer_release_wakes_worker_body();
}

typedef struct
{
	int calls;
} StopWaitSink;

static int stop_wait_write_chunk(void *ctx, const char *buf, int len)
{
	(void) ctx;
	(void) buf;
	return len;
}

static gboolean stop_wait_writable(void *ctx, int timeout_us)
{
	(void) timeout_us;
	((StopWaitSink *) ctx)->calls++;
	return FALSE;
}

static const OutputCoreOps stop_wait_ops = {
	.write_chunk = stop_wait_write_chunk,
	.wait_writable = stop_wait_writable,
};

/* A wake byte drained after stop/failure must not fall through to an
   indefinite device wait: the worker checks status after draining. */
static void test_stopped_or_failed_core_skips_wait(void)
{
	OutputCoreFormat fmt = fmt16(44100, 2);
	StopWaitSink stopped = { 0 };
	StopWaitSink failed = { 0 };
	char data[64] = { 0 };
	output_core *core;

	core = output_core_new(&stop_wait_ops, &stopped);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 64, FALSE, FALSE));
	output_core_set_prebuffer(core, FALSE);
	output_core_stop(core);
	output_core_ring_write(core, data, sizeof data);
	g_assert_false(output_core_pump_once(core));
	g_assert_cmpint(stopped.calls, ==, 0);
	output_core_destroy(core);

	core = output_core_new(&stop_wait_ops, &failed);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 64, FALSE, FALSE));
	output_core_set_prebuffer(core, FALSE);
	g_assert_true(output_core_write(core, data, sizeof data));
	output_core_fail(core);
	g_assert_false(output_core_pump_once(core));
	g_assert_cmpint(failed.calls, ==, 0);
	output_core_stop(core);
	output_core_destroy(core);
}

#endif
