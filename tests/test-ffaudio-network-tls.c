#include "ffaudio-network-internal.h"
#include "Input/ffmpeg/net_i.h"

static void test_tls_verify(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
		.tls = TRUE,
	};
	FfHttpServer *server = server_start(&options);
	GError *error = NULL;
	gchar *ca = ff_test_write_tls_file(ff_test_ca_pem(), &error);

	g_assert_no_error(error);
	gchar *url = g_strdup_printf("https://localhost:%u/ok",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();

	http.ca_file = ca;
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);

	check_result_success(ret);
	g_assert_nonnull(input);
	g_assert_cmpint(input->sample_rate, ==, 48000);
	g_assert_cmpint(input->channels, ==, 1);
	FfDecoder *decoder = NULL;
	FfPcm pcm;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index,
					NULL, &decoder), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	g_assert_cmpint(pcm.frames, >, 0);
	ff_decoder_close(decoder);
	ff_input_close(input);
	g_assert_cmpuint(ff_http_server_requests(server), >=, 1);
	ff_http_server_stop(server);
	g_unlink(ca);
	g_free(ca);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_tls_bad_cert(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
		.tls = TRUE,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("https://localhost:%u/ok",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	g_autofree gchar *saved = g_strdup(g_getenv("SSL_CERT_FILE"));

	g_unsetenv("SSL_CERT_FILE");
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);

	if (ret >= 0)
	{
		ff_input_close(input);
		g_error("untrusted certificate was accepted");
	}
	g_assert_null(input);
	if (saved)
		g_setenv("SSL_CERT_FILE", saved, TRUE);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_tls_bad_hostname(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
		.tls = TRUE,
	};
	FfHttpServer *server = server_start(&options);
	GError *error = NULL;
	gchar *ca = ff_test_write_tls_file(ff_test_ca_pem(), &error);

	g_assert_no_error(error);
	gchar *url = g_strdup_printf("https://127.0.0.1:%u/ok",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();

	http.ca_file = ca;
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);

	if (ret >= 0)
	{
		ff_input_close(input);
		g_error("hostname mismatch was accepted");
	}
	g_assert_null(input);
	ff_http_server_stop(server);
	g_unlink(ca);
	g_free(ca);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_redirect(const char *path)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u%s",
				     ff_http_server_port(server), path);
	FfHttpOptions http = default_options();
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);

	check_result_success(ret);
	ff_input_close(input);
	g_assert_cmpuint(ff_http_server_requests(server), >=, 2);
	gchar *last = ff_http_server_last_request(server);

	g_test_message("last request: %s", last ? last : "(null)");
	g_assert_nonnull(last);
	g_assert_nonnull(strstr(last, "GET /ok "));
	g_free(last);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_redirect_abs(void)
{
	test_redirect("/redirect-abs");
}

static void test_redirect_rel(void)
{
	test_redirect("/redirect-rel");
}

static void test_redirect_reject(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = server_start(&options);
	const char *paths[] = { "/redirect-loop", "/redirect-scheme" };

	for (gsize i = 0; i < G_N_ELEMENTS(paths); i++)
	{
		gchar *url = g_strdup_printf("http://127.0.0.1:%u%s",
					     ff_http_server_port(server),
					     paths[i]);
		FfHttpOptions http = default_options();
		FfInput *input = NULL;
		int ret = ff_input_open_url(url,
					    &ffaudio_policy,
					    &http, NULL, &input);

		g_assert_cmpint(ret, <, 0);
		g_assert_null(input);
		g_free(url);
	}
	ff_http_server_stop(server);
	g_byte_array_unref(wav);
}

static void test_proxy_http(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
		.mode = FF_HTTP_PROXY,
		.proxy_auth = TRUE,
		.proxy_user = "user",
		.proxy_pass = "pass",
	};
	FfHttpServer *server = server_start(&options);
	FfHttpOptions http = default_options();

	http.use_proxy = TRUE;
	http.proxy_host = "127.0.0.1";
	http.proxy_port = ff_http_server_port(server);
	http.proxy_use_auth = TRUE;
	http.proxy_user = "user";
	http.proxy_pass = "pass";
	FfInput *input = NULL;
	int ret = ff_input_open_url("http://radio.example:8080/audio.wav",
				    &ffaudio_policy, &http, NULL,
				    &input);

	check_result_success(ret);
	ff_input_close(input);
	gchar *last = ff_http_server_last_request(server);

	g_assert_nonnull(last);
	g_assert_nonnull(strstr(last,
		"GET http://radio.example:8080/audio.wav HTTP/1.1"));
	g_assert_nonnull(strstr(last, "Host: radio.example:8080"));
	g_assert_nonnull(strstr(last,
		"Proxy-Authorization: Basic dXNlcjpwYXNz"));
	g_free(last);
	ff_http_server_stop(server);
	g_byte_array_unref(wav);
}

static void test_proxy_auth_failure(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
		.mode = FF_HTTP_PROXY,
		.proxy_auth = TRUE,
		.proxy_user = "user",
		.proxy_pass = "pass",
	};
	FfHttpServer *server = server_start(&options);
	FfHttpOptions http = default_options();

	http.use_proxy = TRUE;
	http.proxy_host = "127.0.0.1";
	http.proxy_port = ff_http_server_port(server);
	FfInput *input = NULL;
	int ret = ff_input_open_url("http://radio.example/audio.wav",
				    &ffaudio_policy, &http, NULL,
				    &input);

	g_assert_cmpint(ret, <, 0);
	g_assert_null(input);
	ff_http_server_stop(server);
	g_byte_array_unref(wav);
}

static void test_proxy_https_connect(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions origin_options = {
		.body = wav->data,
		.body_len = wav->len,
		.tls = TRUE,
	};
	FfHttpServer *origin = server_start(&origin_options);

	FfHttpServerOptions proxy_options = {
		.body = wav->data,
		.body_len = wav->len,
		.mode = FF_HTTP_PROXY,
		.proxy_auth = TRUE,
		.proxy_user = "user",
		.proxy_pass = "pass",
		.tunnel_host = "127.0.0.1",
		.tunnel_port = ff_http_server_port(origin),
	};
	FfHttpServer *proxy = server_start(&proxy_options);
	GError *error = NULL;
	gchar *ca = ff_test_write_tls_file(ff_test_ca_pem(), &error);

	g_assert_no_error(error);
	gchar *url = g_strdup_printf("https://localhost:%u/ok",
				     ff_http_server_port(origin));
	FfHttpOptions http = default_options();

	http.use_proxy = TRUE;
	http.proxy_host = "127.0.0.1";
	http.proxy_port = ff_http_server_port(proxy);
	http.proxy_use_auth = TRUE;
	http.proxy_user = "user";
	http.proxy_pass = "pass";
	http.ca_file = ca;
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);

	check_result_success(ret);
	ff_input_close(input);
	gchar *last = ff_http_server_last_request(proxy);

	g_assert_nonnull(last);
	g_assert_nonnull(strstr(last, "CONNECT localhost:"));
	g_assert_nonnull(strstr(last,
		"Proxy-Authorization: Basic dXNlcjpwYXNz"));
	g_assert_cmpuint(ff_http_server_requests(origin), >=, 1);
	g_free(last);
	ff_http_server_stop(proxy);
	ff_http_server_stop(origin);
	g_unlink(ca);
	g_free(ca);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_dns_success(void)
{
	GError *error = NULL;
	FfDnsServer *dns = ff_dns_server_start(FALSE, "127.0.0.1", &error);

	g_assert_no_error(error);
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *dns_address = g_strdup_printf("127.0.0.1:%u",
					     ff_dns_server_port(dns));
	gchar *url = g_strdup_printf("http://radio.test:%u/ok",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();

	http.dns_server = dns_address;
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);

	check_result_success(ret);
	ff_input_close(input);
	g_assert_cmpuint(ff_dns_server_queries(dns), >=, 1);
	g_assert_cmpuint(ff_http_server_requests(server), >=, 1);
	ff_http_server_stop(server);
	ff_dns_server_stop(dns);
	g_free(url);
	g_free(dns_address);
	g_byte_array_unref(wav);
}

static void test_dns_stalled_cancel(void)
{
	GError *error = NULL;
	FfDnsServer *dns = ff_dns_server_start(TRUE, NULL, &error);

	g_assert_no_error(error);
	gchar *dns_address = g_strdup_printf("127.0.0.1:%u",
					     ff_dns_server_port(dns));
	FfHttpOptions http = default_options();

	http.timeout_ms = 5000;
	http.dns_server = dns_address;
	OpenJob job;

	open_job_start(&job, "http://stalled.test/ok", &http);
	gint64 wait_until = g_get_monotonic_time() + G_TIME_SPAN_SECOND;
	while (ff_dns_server_queries(dns) == 0)
	{
		if (g_get_monotonic_time() >= wait_until)
			g_error("DNS query was not sent");
		g_usleep(1000);
	}
	gint64 start = g_get_monotonic_time();
	ff_cancel_request(&job.cancel);
	open_job_wait(&job, FFAUDIO_MAX_CANCEL_MS);
	gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

	g_assert_cmpint(job.ret, ==, AVERROR_EXIT);
	g_assert_cmpint(elapsed, <, FFAUDIO_MAX_CANCEL_MS);
	ff_dns_server_stop(dns);
	g_free(dns_address);
}

static void test_dns_stalled_timeout(void)
{
	GError *error = NULL;
	FfDnsServer *dns = ff_dns_server_start(TRUE, NULL, &error);

	g_assert_no_error(error);
	gchar *dns_address = g_strdup_printf("127.0.0.1:%u",
					     ff_dns_server_port(dns));
	FfHttpOptions http = default_options();

	http.timeout_ms = 150;
	http.dns_server = dns_address;
	gint64 start = g_get_monotonic_time();
	FfInput *input = NULL;
	int ret = ff_input_open_url("http://stalled.test/ok",
				    &ffaudio_policy, &http, NULL,
				    &input);
	gint64 elapsed = (g_get_monotonic_time() - start) / 1000;

	g_assert_cmpint(ret, <, 0);
	g_assert_cmpint(ret, !=, AVERROR_EXIT);
	g_assert_cmpint(elapsed, <, 1000);
	g_assert_null(input);
	ff_dns_server_stop(dns);
	g_free(dns_address);
}

static void test_dns_empty_a_falls_back(void)
{
	GError *error = NULL;
	FfDnsServer *dns = ff_dns_server_start_empty_a("::1", &error);

	g_assert_no_error(error);
	gchar *dns_address = g_strdup_printf("127.0.0.1:%u",
					     ff_dns_server_port(dns));
	FfHttpOptions http = default_options();

	http.dns_server = dns_address;
	GList *addresses = NULL;
	gint64 start = g_get_monotonic_time();
	int ret = ff_dns_resolve("empty-a.test", &http, NULL,
				 g_get_monotonic_time() +
				 5 * G_TIME_SPAN_SECOND, &addresses);
	gint64 elapsed_ms = (g_get_monotonic_time() - start) / 1000;

	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpuint(ff_dns_server_queries(dns), ==, 2);
	g_assert_cmpint(elapsed_ms, <, 1000);
	g_assert_nonnull(addresses);
	GInetAddress *addr = addresses->data;

	g_assert_cmpint(g_inet_address_get_family(addr), ==,
			G_SOCKET_FAMILY_IPV6);
	g_autofree gchar *text = g_inet_address_to_string(addr);

	g_assert_cmpstr(text, ==, "::1");
	g_list_free_full(addresses, g_object_unref);
	ff_dns_server_stop(dns);
	g_free(dns_address);
}


void ffaudio_register_network_tls_tests(void)
{
	g_test_add_func("/ffaudio/network/tls/verify", test_tls_verify);
	g_test_add_func("/ffaudio/network/tls/bad-cert", test_tls_bad_cert);
	g_test_add_func("/ffaudio/network/tls/bad-hostname",
			test_tls_bad_hostname);
	g_test_add_func("/ffaudio/network/redirect/absolute",
			test_redirect_abs);
	g_test_add_func("/ffaudio/network/redirect/relative",
			test_redirect_rel);
	g_test_add_func("/ffaudio/network/redirect/reject",
			test_redirect_reject);
	g_test_add_func("/ffaudio/network/proxy/http", test_proxy_http);
	g_test_add_func("/ffaudio/network/proxy/auth-failure",
			test_proxy_auth_failure);
	g_test_add_func("/ffaudio/network/proxy/https-connect",
			test_proxy_https_connect);
	g_test_add_func("/ffaudio/network/dns/success", test_dns_success);
	g_test_add_func("/ffaudio/network/dns/stalled-cancel",
			test_dns_stalled_cancel);
	g_test_add_func("/ffaudio/network/dns/stalled-timeout",
			test_dns_stalled_timeout);
	g_test_add_func("/ffaudio/network/dns/empty-a-fallback",
			test_dns_empty_a_falls_back);
}
