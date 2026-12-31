#include "ffaudio-network-internal.h"

static GByteArray *pattern_body(guint size)
{
	GByteArray *body = g_byte_array_new();

	for (guint i = 0; i < size; i++)
	{
		guint8 value = (guint8)(i % 251);

		g_byte_array_append(body, &value, 1);
	}
	return body;
}

static int read_stream_all(FfHttpStream *stream, GByteArray *out)
{
	guint8 buffer[1024];

	for (;;)
	{
		int ret = ff_http_stream_read(stream, buffer, sizeof buffer);

		if (ret <= 0)
			return ret;
		g_byte_array_append(out, buffer, (guint)ret);
	}
}

static void test_reconnect_timeout(void)
{
	GByteArray *body = pattern_body(1000);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/reconnect-timeout",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();

	http.timeout_ms = 400;
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	GByteArray *read = g_byte_array_new();

	ret = read_stream_all(stream, read);
	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpuint(read->len, ==, body->len);
	g_assert_cmpmem(read->data, read->len, body->data, body->len);
	g_assert_cmpuint(ff_http_server_requests(server), >=, 2);
	g_assert_cmpuint(ff_http_server_requests(server), <=, 3);
	ff_http_stream_destroy(stream);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_byte_array_unref(read);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_reconnect_retry(void)
{
	GByteArray *body = pattern_body(1000);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/reconnect-retry",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	GByteArray *read = g_byte_array_new();

	ret = read_stream_all(stream, read);
	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpuint(read->len, ==, body->len);
	g_assert_cmpmem(read->data, read->len, body->data, body->len);
	g_assert_cmpuint(ff_http_server_requests(server), ==, 3);
	ff_http_stream_destroy(stream);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_byte_array_unref(read);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_icy_redirect_plain(void)
{
	GByteArray *body = pattern_body(1000);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/icy-redirect",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	GByteArray *read = g_byte_array_new();

	ret = read_stream_all(stream, read);
	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpuint(read->len, ==, body->len);
	g_assert_cmpmem(read->data, read->len, body->data, body->len);
	g_assert_cmpint(ff_http_stream_size(stream), ==, -1);
	g_assert_cmpuint(ff_http_server_requests(server), ==, 3);
	ff_http_stream_destroy(stream);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_byte_array_unref(read);
	g_free(url);
	g_byte_array_unref(body);
}

void ffaudio_register_network_reconnect_tests(void)
{
	g_test_add_func("/ffaudio/network/radio/reconnect-timeout",
			test_reconnect_timeout);
	g_test_add_func("/ffaudio/network/radio/reconnect-retry",
			test_reconnect_retry);
	g_test_add_func("/ffaudio/network/radio/icy-redirect",
			test_icy_redirect_plain);
}
