#include "ffaudio-network-internal.h"

static int stalled_listener(guint *port_out, int *dummy_out)
{
	int listener = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
	struct sockaddr_in addr = {
		.sin_family = AF_INET,
		.sin_addr.s_addr = htonl(INADDR_LOOPBACK),
		.sin_port = 0,
	};

	g_assert_cmpint(listener, >=, 0);
	int bound = bind(listener, (struct sockaddr *) &addr, sizeof addr);
	int listening = listen(listener, 0);
	socklen_t len = sizeof addr;
	int named = getsockname(listener, (struct sockaddr *) &addr, &len);

	g_assert_cmpint(bound, ==, 0);
	g_assert_cmpint(listening, ==, 0);
	g_assert_cmpint(named, ==, 0);
	*port_out = ntohs(addr.sin_port);
	int dummy = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK,
			   0);

	g_assert_cmpint(dummy, >=, 0);
	(void) connect(dummy, (struct sockaddr *) &addr, sizeof addr);
	*dummy_out = dummy;
	return listener;
}

static void test_connect_stalled_cancel(void)
{
	guint port;
	int dummy;
	int listener = stalled_listener(&port, &dummy);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/ok", port);
	FfHttpOptions http = default_options();

	http.timeout_ms = 5000;
	OpenJob job;

	open_job_start(&job, url, &http);
	g_usleep(100 * 1000);
	int done = g_atomic_int_get(&job.done);
	g_assert_cmpint(done, ==, 0);
	gint64 start = g_get_monotonic_time();
	ff_cancel_request(&job.cancel);
	open_job_wait(&job, FFAUDIO_MAX_CANCEL_MS);
	gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

	g_assert_cmpint(job.ret, ==, AVERROR_EXIT);
	g_assert_cmpint(elapsed, <, FFAUDIO_MAX_CANCEL_MS);
	close(dummy);
	close(listener);
	g_free(url);
}

static void test_connect_stalled_timeout(void)
{
	guint port;
	int dummy;
	int listener = stalled_listener(&port, &dummy);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/ok", port);
	FfHttpOptions http = default_options();

	http.timeout_ms = 150;
	gint64 start = g_get_monotonic_time();
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);
	gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

	g_assert_cmpint(ret, <, 0);
	g_assert_cmpint(ret, !=, AVERROR_EXIT);
	g_assert_cmpint(elapsed, <, 1000);
	g_assert_null(input);
	close(dummy);
	close(listener);
	g_free(url);
}

static void test_headers_stalled(const char *path, gboolean cancel)
{
	GByteArray *body = g_byte_array_new();
	guint8 fill[256];

	memset(fill, 'x', sizeof fill);
	g_byte_array_append(body, fill, sizeof fill);
	FfHttpServerOptions server_options = {
		.body = body->data,
		.body_len = body->len,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u%s",
				     ff_http_server_port(server), path);

	if (cancel)
	{
		FfHttpOptions http = default_options();

		http.timeout_ms = 5000;
		OpenJob job;

		open_job_start(&job, url, &http);
		g_assert_true(ff_http_server_wait_requests(server, 1, 1000));
		gint64 start = g_get_monotonic_time();
		ff_cancel_request(&job.cancel);
		open_job_wait(&job, FFAUDIO_MAX_CANCEL_MS);
		gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

		g_assert_cmpint(job.ret, ==, AVERROR_EXIT);
		g_assert_cmpint(elapsed, <, FFAUDIO_MAX_CANCEL_MS);
	}
	else
	{
		FfHttpOptions http = default_options();

		http.timeout_ms = 150;
		gint64 start = g_get_monotonic_time();
		FfInput *input = NULL;
		int ret = ff_input_open_url(url,
					    &ffaudio_policy,
					    &http, NULL, &input);
		gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

		g_assert_cmpint(ret, <, 0);
		g_assert_cmpint(elapsed, <, 1000);
		g_assert_null(input);
	}
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_headers_stall_cancel(void)
{
	test_headers_stalled("/stall-headers", TRUE);
}

static void test_headers_partial_cancel(void)
{
	test_headers_stalled("/partial-headers", TRUE);
}

static void test_headers_stall_timeout(void)
{
	test_headers_stalled("/stall-headers", FALSE);
}

static void test_headers_disconnect(void)
{
	GByteArray *body = g_byte_array_new();
	FfHttpServerOptions server_options = {
		.body = body->data,
		.body_len = body->len,
	};
	FfHttpServer *server = server_start(&server_options);

	for (const char *path = "/truncated-headers"; path;
	     path = !strcmp(path, "/truncated-headers") ? "/disconnect" : NULL)
	{
		gchar *url = g_strdup_printf("http://127.0.0.1:%u%s",
					     ff_http_server_port(server), path);
		FfHttpOptions http = default_options();
		FfInput *input = NULL;
		gint64 start = g_get_monotonic_time();
		int ret = ff_input_open_url(url,
					    &ffaudio_policy,
					    &http, NULL, &input);
		gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

		g_assert_cmpint(ret, <, 0);
		g_assert_cmpint(elapsed, <, 1000);
		g_assert_null(input);
		g_free(url);
	}
	ff_http_server_stop(server);
	g_byte_array_unref(body);
}

static void test_prebuffer_stalled(gboolean cancel)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
		.stall_after = 128,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/stall-body",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();

	http.buffer_kb = 4;
	http.prebuffer_percent = 50;
	http.timeout_ms = cancel ? 5000 : 150;

	if (cancel)
	{
		OpenJob job;

		open_job_start(&job, url, &http);
		g_assert_true(ff_http_server_wait_requests(server, 1, 1000));
		g_usleep(50 * 1000);
		int done = g_atomic_int_get(&job.done);
	g_assert_cmpint(done, ==, 0);
		gint64 start = g_get_monotonic_time();
		ff_cancel_request(&job.cancel);
		open_job_wait(&job, FFAUDIO_MAX_CANCEL_MS);
		gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

		g_assert_cmpint(job.ret, ==, AVERROR_EXIT);
		g_assert_cmpint(elapsed, <, FFAUDIO_MAX_CANCEL_MS);
	}
	else
	{
		gint64 start = g_get_monotonic_time();
		FfInput *input = NULL;
		int ret = ff_input_open_url(url,
					    &ffaudio_policy,
					    &http, NULL, &input);
		gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

		g_assert_cmpint(ret, <, 0);
		g_assert_cmpint(elapsed, <, 1000);
		g_assert_null(input);
	}
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_prebuffer_cancel(void)
{
	test_prebuffer_stalled(TRUE);
}

static void test_prebuffer_timeout(void)
{
	test_prebuffer_stalled(FALSE);
}

typedef struct
{
	FfHttpStream *stream;
	FfCancel *cancel;
	guint8 buffer[4096];
	int ret;
	gint done;
	GThread *thread;
} ReadJob;

static gpointer read_job_thread(gpointer data)
{
	ReadJob *job = data;

	job->ret = ff_http_stream_read(job->stream, job->buffer,
				       sizeof job->buffer);
	g_atomic_int_set(&job->done, 1);
	return NULL;
}

static void wait_read_job(ReadJob *job, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() + (gint64) timeout_ms * 1000;

	while (!g_atomic_int_get(&job->done))
	{
		if (g_get_monotonic_time() >= deadline)
			g_error("network read did not finish within %u ms",
				timeout_ms);
		g_usleep(1000);
	}
	g_thread_join(job->thread);
}

static void test_read_stalled_cancel(void)
{
	GByteArray *body = g_byte_array_new();
	guint8 fill[256];

	memset(fill, 'r', sizeof fill);
	g_byte_array_append(body, fill, sizeof fill);
	FfHttpServerOptions server_options = {
		.body = body->data,
		.body_len = body->len,
		.stall_after = 64,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/stall-body",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	FfCancel cancel = { 0 };
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, &http, &cancel, &stream);

	g_assert_cmpint(ret, ==, 0);
	guint8 buffer[4096];
	g_assert_cmpint(ff_http_stream_read(stream, buffer, 64), ==, 64);
	g_assert_true(ff_http_server_wait_requests(server, 1, 1000));
	ReadJob job = { .stream = stream, .cancel = &cancel };

	job.thread = g_thread_new("read-job", read_job_thread, &job);
	g_usleep(50 * 1000);
	int done = g_atomic_int_get(&job.done);
	g_assert_cmpint(done, ==, 0);
	gint64 start = g_get_monotonic_time();
	ff_cancel_request(&cancel);
	wait_read_job(&job, FFAUDIO_MAX_CANCEL_MS);
	gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

	g_assert_cmpint(job.ret, ==, AVERROR_EXIT);
	g_assert_cmpint(elapsed, <, FFAUDIO_MAX_CANCEL_MS);
	ff_http_stream_destroy(stream);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_read_stalled_timeout(void)
{
	GByteArray *body = g_byte_array_new();
	guint8 fill[256];

	memset(fill, 'r', sizeof fill);
	g_byte_array_append(body, fill, sizeof fill);
	FfHttpServerOptions server_options = {
		.body = body->data,
		.body_len = body->len,
		.stall_after = 0,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/stall-body",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();

	http.timeout_ms = 150;
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	guint8 buffer[16];
	gint64 start = g_get_monotonic_time();
	ret = ff_http_stream_read(stream, buffer, sizeof buffer);
	gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

	g_assert_cmpint(ret, <, 0);
	g_assert_cmpint(elapsed, <, 1000);
	ff_http_stream_destroy(stream);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
}

static void check_stream_body(const char *path, gboolean expect_error)
{
	GByteArray *body = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions server_options = {
		.body = body->data,
		.body_len = body->len,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u%s",
				     ff_http_server_port(server), path);
	FfHttpOptions http = default_options();
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	guint8 buffer[1024];
	gsize total = 0;
	int result = 0;

	for (;;)
	{
		result = ff_http_stream_read(stream, buffer, sizeof buffer);
		if (result <= 0)
			break;
		total += (gsize) result;
	}
	if (expect_error)
	{
		g_assert_cmpint(result, <, 0);
	}
	else
	{
		g_assert_cmpint(result, ==, 0);
		g_assert_cmpuint(total, ==, body->len);
	}
	ff_http_stream_destroy(stream);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_read_truncated(void)
{
	check_stream_body("/truncated", TRUE);
}

static void test_read_chunked(void)
{
	check_stream_body("/chunked", FALSE);
}

static void test_read_chunked_truncated(void)
{
	check_stream_body("/chunked-truncated", TRUE);
}

static void test_read_close_delimited(void)
{
	check_stream_body("/close-delimited", FALSE);
}


static void test_read_error_propagation(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/truncated",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	guint8 buffer[1024];
	gboolean saw_error = FALSE;

	for (;;)
	{
		ret = ff_http_stream_read(stream, buffer, sizeof buffer);
		if (ret < 0)
		{
			saw_error = TRUE;
			break;
		}
		if (ret == 0)
			break;
	}
	g_assert_true(saw_error);
	ff_http_stream_destroy(stream);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}


void ffaudio_register_network_stall_tests(void)
{
	g_test_add_func("/ffaudio/network/connect/stalled-cancel",
			test_connect_stalled_cancel);
	g_test_add_func("/ffaudio/network/connect/stalled-timeout",
			test_connect_stalled_timeout);
	g_test_add_func("/ffaudio/network/headers/stalled-cancel",
			test_headers_stall_cancel);
	g_test_add_func("/ffaudio/network/headers/partial-cancel",
			test_headers_partial_cancel);
	g_test_add_func("/ffaudio/network/headers/stalled-timeout",
			test_headers_stall_timeout);
	g_test_add_func("/ffaudio/network/headers/disconnect",
			test_headers_disconnect);
	g_test_add_func("/ffaudio/network/prebuffer/stalled-cancel",
			test_prebuffer_cancel);
	g_test_add_func("/ffaudio/network/prebuffer/stalled-timeout",
			test_prebuffer_timeout);
	g_test_add_func("/ffaudio/network/read/stalled-cancel",
			test_read_stalled_cancel);
	g_test_add_func("/ffaudio/network/read/stalled-timeout",
			test_read_stalled_timeout);
	g_test_add_func("/ffaudio/network/read/truncated",
			test_read_truncated);
	g_test_add_func("/ffaudio/network/read/chunked", test_read_chunked);
	g_test_add_func("/ffaudio/network/read/chunked-truncated",
			test_read_chunked_truncated);
	g_test_add_func("/ffaudio/network/read/close-delimited",
			test_read_close_delimited);
	g_test_add_func("/ffaudio/network/read/error-propagation",
			test_read_error_propagation);
}
