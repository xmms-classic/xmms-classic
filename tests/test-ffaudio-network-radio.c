#include "ffaudio-network-internal.h"
typedef struct
{
	GPtrArray *titles;
} TitleLog;

static void record_title(gpointer data, const gchar *title)
{
	TitleLog *log = data;
	g_ptr_array_add(log->titles, g_strdup(title));
}

static GByteArray *live_wav(guint frames, guint channels)
{
	GByteArray *wav = ffaudio_network_wav(frames, channels);
	memset(wav->data + 4, 0xff, 4);
	memset(wav->data + 40, 0xff, 4);
	return wav;
}

static GByteArray *icy_block(const char *title)
{
	gsize text_len = 0;
	gchar *text = NULL;
	if (title)
	{
		text = g_strdup_printf("StreamTitle='%s';", title);
		text_len = strlen(text);
	}
	gsize padded = ((text_len + 15) / 16) * 16;
	g_assert_cmpuint(padded / 16, <=, 255);
	GByteArray *block = g_byte_array_new();
	guint8 length = (guint8)(padded / 16);
	g_byte_array_append(block, &length, 1);
	if (padded > 0)
	{
		guint8 *zero = g_malloc0(padded);
		memcpy(zero, text, text_len);
		g_byte_array_append(block, zero, padded);
		g_free(zero);
	}
	g_free(text);
	return block;
}

static GByteArray *icy_channel(const guint8 *audio, gsize len, guint metaint,
			       const char *const *titles, guint title_count,
			       gsize *first_block_end)
{
	GByteArray *out = g_byte_array_new();
	gsize pos = 0;
	guint used = 0;
	if (first_block_end)
		*first_block_end = 0;
	while (pos < len)
	{
		gsize chunk = MIN((gsize) metaint, len - pos);

		g_byte_array_append(out, audio + pos, chunk);
		pos += chunk;
		if (pos >= len)
			break;
		GByteArray *block = icy_block(used < title_count ?
					      titles[used++] : NULL);

		g_byte_array_append(out, block->data, block->len);
		if (first_block_end && *first_block_end == 0)
			*first_block_end = out->len;
		g_byte_array_unref(block);
	}
	return out;
}

static gboolean titles_include(const GPtrArray *titles, const char *title)
{
	for (guint i = 0; i < titles->len; i++)
		if (g_strcmp0(g_ptr_array_index(titles, i), title) == 0)
			return TRUE;
	return FALSE;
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

static void test_icy_titles(void)
{
	GByteArray *wav = live_wav(24000, 1);
	const char *titles[] = { "Station One", "Don't Stop", "Station Two",
				 "It\\'s Fine" };
	GByteArray *body = icy_channel(wav->data, wav->len, 8192,
				       titles, G_N_ELEMENTS(titles), NULL);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 8192,
		.icy_name = "Test Radio",
		.icy_status = TRUE,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/icy-status",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	TitleLog log = { .titles = g_ptr_array_new_with_free_func(g_free) };
	FfInput *input = NULL;
	http.metadata_callback = record_title;
	http.metadata_userdata = &log;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http, NULL, &input);
	check_result_success(ret);
	gchar *last = ff_http_server_last_request(server);

	g_assert_nonnull(last);
	g_assert_nonnull(strstr(last, "Icy-MetaData: 1"));
	g_free(last);
	FfDecoder *decoder = NULL;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index,
					NULL, &decoder), ==, 0);
	guint frames = 0;
	FfPcm pcm;
	int frame_ret;
	while ((frame_ret = ff_decoder_read(decoder, &pcm)) == 0)
		frames += (guint)pcm.frames;
	g_assert_cmpint(frame_ret, ==, AVERROR_EOF);
	g_assert_cmpuint(frames, ==, 24000);
	ff_decoder_close(decoder);
	ff_input_close(input);
	g_assert_cmpuint(log.titles->len, >=, 4);
	g_assert_cmpstr(g_ptr_array_index(log.titles, 0), ==, "Test Radio");
	g_assert_true(titles_include(log.titles, "Station One"));
	g_assert_true(titles_include(log.titles, "Don't Stop"));
	g_assert_cmpstr(g_ptr_array_index(log.titles,
		log.titles->len - 1), ==, "It's Fine");
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_ptr_array_unref(log.titles);
	g_free(url);
	g_byte_array_unref(body);
	g_byte_array_unref(wav);
}

static void test_icy_title_bounds(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	gchar *huge = g_malloc(4001);
	gchar *huge_name = g_malloc(1025);
	memset(huge, 'B', 4000);
	huge[10] = (char)0xff;
	huge[11] = 1;
	huge[4000] = '\0';
	memset(huge_name, 0xff, 1024);
	huge_name[1024] = '\0';
	const char *titles[] = { huge };
	GByteArray *body = icy_channel(wav->data, wav->len, 4096,
				       titles, 1, NULL);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
		.icy_name = huge_name,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/ok",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	TitleLog log = { .titles = g_ptr_array_new_with_free_func(g_free) };
	FfHttpStream *stream = NULL;
	http.metadata_callback = record_title;
	http.metadata_userdata = &log;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	GByteArray *read = g_byte_array_new();
	int result = read_stream_all(stream, read);

	g_assert_cmpint(result, ==, 0);
	g_assert_cmpuint(read->len, ==, wav->len);
	g_assert_cmpmem(read->data, read->len, wav->data, wav->len);
	g_assert_cmpuint(log.titles->len, >=, 1);
	gboolean saw_b = FALSE;
	for (guint i = 0; i < log.titles->len; i++)
	{
		const gchar *title = g_ptr_array_index(log.titles, i);

		g_assert_cmpuint(strlen(title), <=, 1024);
		g_assert_true(g_utf8_validate(title, -1, NULL));
		if (strchr(title, 'B'))
			saw_b = TRUE;
	}
	g_assert_true(saw_b);
	ff_http_stream_destroy(stream);
	g_byte_array_unref(read);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_ptr_array_unref(log.titles);
	g_free(huge);
	g_free(huge_name);
	g_free(url);
	g_byte_array_unref(body);
	g_byte_array_unref(wav);
}

static void test_invalid_metaint(void)
{
	GByteArray *body = g_byte_array_new();
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/icy-invalid",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http, NULL, &input);

	g_assert_cmpint(ret, <, 0);
	g_assert_null(input);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_unknown_duration_and_seek(void)
{
	GByteArray *wav = live_wav(24000, 1);
	const char *titles[] = { "Live Title" };
	GByteArray *body = icy_channel(wav->data, wav->len, 4096,
				       titles, 1, NULL);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
		.icy_name = "Live Radio",
		.stall_after = body->len,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/close-delimited",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http, NULL, &input);
	check_result_success(ret);
	g_assert_cmpint(input->duration_ms, ==, -1);
	ff_input_close(input);
	FfHttpStream *stream = NULL;
	ret = ff_http_stream_open(url, &http, NULL, &stream);
	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpint(ff_http_stream_size(stream), ==, -1);
	guint8 header[44];
	int got = ff_http_stream_read(stream, header, sizeof header);

	g_assert_cmpint(got, ==, (int)sizeof header);
	g_assert_cmpmem(header, sizeof header, wav->data, sizeof header);
	guint requests = ff_http_server_requests(server);

	g_assert_cmpint(ff_http_stream_seek(stream, 1000, SEEK_SET), <, 0);
	g_assert_cmpint(ff_http_stream_seek(stream, 0, SEEK_END), <, 0);
	g_assert_cmpuint(ff_http_server_requests(server), ==, requests);
	guint8 next[16];

	g_assert_cmpint(ff_http_stream_read(stream, next, sizeof next), ==,
			(int)sizeof next);
	g_assert_cmpmem(next, sizeof next, wav->data + sizeof header,
			sizeof next);
	ff_http_stream_destroy(stream);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
	g_byte_array_unref(wav);
}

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

static void test_reconnect_success(void)
{
	GByteArray *body = pattern_body(1000);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/reconnect",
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
	g_assert_cmpuint(ff_http_server_requests(server), ==, 2);
	ff_http_stream_destroy(stream);
	ff_http_server_stop(server);
	g_byte_array_unref(read);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_reconnect_limit(void)
{
	GByteArray *body = pattern_body(500);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/reconnect-limit",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	GByteArray *read = g_byte_array_new();
	ret = read_stream_all(stream, read);
	g_assert_cmpint(ret, <, 0);
	g_assert_cmpuint(read->len, ==, body->len * 3);
	g_assert_cmpuint(ff_http_server_requests(server), ==, 3);
	ff_http_stream_destroy(stream);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_byte_array_unref(read);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_reconnect_continue_icy(void)
{
	GByteArray *wav = ffaudio_network_wav(24000, 1);
	const char *titles[] = { "First Song", "Second Song" };
	gsize split = 0;
	GByteArray *body = icy_channel(wav->data, wav->len, 8192,
				       titles, G_N_ELEMENTS(titles), &split);

	g_assert_cmpuint(split, >, 0);
	g_assert_cmpuint(split, <, body->len);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 8192,
		.stall_after = split,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/reconnect-continue",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	TitleLog log = { .titles = g_ptr_array_new_with_free_func(g_free) };
	FfHttpStream *stream = NULL;
	http.metadata_callback = record_title;
	http.metadata_userdata = &log;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	GByteArray *read = g_byte_array_new();
	ret = read_stream_all(stream, read);
	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpuint(read->len, ==, wav->len);
	g_assert_cmpmem(read->data, read->len, wav->data, wav->len);
	g_assert_cmpuint(ff_http_server_requests(server), ==, 2);
	g_assert_cmpuint(log.titles->len, >=, 2);
	g_assert_cmpstr(g_ptr_array_index(log.titles,
		log.titles->len - 1), ==, "Second Song");
	ff_http_stream_destroy(stream);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_ptr_array_unref(log.titles);
	g_byte_array_unref(read);
	g_free(url);
	g_byte_array_unref(body);
	g_byte_array_unref(wav);
}

static void test_icy_stream_save(void)
{
	GByteArray *wav = ffaudio_network_wav(24000, 1);
	const char *titles[] = { "Saved Song" };
	GByteArray *body = icy_channel(wav->data, wav->len, 8192,
				       titles, G_N_ELEMENTS(titles), NULL);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 8192,
		.icy_name = "Saved Radio",
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/ok",
				     ff_http_server_port(server));
	gchar *dir = g_dir_make_tmp("xmms-save-icy.XXXXXX", NULL);
	g_assert_nonnull(dir);
	FfHttpOptions http = default_options();
	http.save_dir = dir;
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);
	g_assert_cmpint(ret, ==, 0);
	GByteArray *read = g_byte_array_new();
	ret = read_stream_all(stream, read);
	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpuint(read->len, ==, wav->len);
	g_assert_cmpmem(read->data, read->len, wav->data, wav->len);
	ff_http_stream_destroy(stream);
	g_autofree gchar *path = g_strdup_printf("%s/ok.stream", dir);
	g_autofree gchar *saved = NULL;
	gsize saved_len = 0;
	gboolean read_saved = g_file_get_contents(path, &saved, &saved_len,
						   NULL);
	g_assert_true(read_saved);
	g_assert_cmpuint(saved_len, ==, wav->len);
	g_assert_cmpmem(saved, saved_len, wav->data, wav->len);
	g_unlink(path);
	g_rmdir(dir);
	g_free(dir);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_byte_array_unref(read);
	g_free(url);
	g_byte_array_unref(body);
	g_byte_array_unref(wav);
}

static void test_stalled_radio_cleanup(void)
{
	GByteArray *body = pattern_body(8192);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
		.icy_name = "Stalled Radio",
		.stall_after = 4096,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/stall-body",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	TitleLog log = { .titles = g_ptr_array_new_with_free_func(g_free) };
	FfHttpStream *stream = NULL;
	http.metadata_callback = record_title;
	http.metadata_userdata = &log;
	int ret = ff_http_stream_open(url, &http, NULL, &stream);

	g_assert_cmpint(ret, ==, 0);
	guint8 buffer[64];
	g_assert_cmpint(ff_http_stream_read(stream, buffer,
					    sizeof buffer), ==, 64);
	g_assert_cmpuint(log.titles->len, ==, 1);
	g_assert_cmpstr(g_ptr_array_index(log.titles, 0), ==, "Stalled Radio");
	ff_http_stream_destroy(stream);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_ptr_array_unref(log.titles);
	g_free(url);
	g_byte_array_unref(body);
}

void ffaudio_register_network_radio_tests(void)
{
	g_test_add_func("/ffaudio/network/radio/icy-titles",
			test_icy_titles);
	g_test_add_func("/ffaudio/network/radio/icy-title-bounds",
			test_icy_title_bounds);
	g_test_add_func("/ffaudio/network/radio/icy-invalid-metaint",
			test_invalid_metaint);
	g_test_add_func("/ffaudio/network/radio/unknown-duration-seek",
			test_unknown_duration_and_seek);
	g_test_add_func("/ffaudio/network/radio/reconnect",
			test_reconnect_success);
	g_test_add_func("/ffaudio/network/radio/reconnect-limit",
			test_reconnect_limit);
	g_test_add_func("/ffaudio/network/radio/reconnect-continue",
			test_reconnect_continue_icy);
	g_test_add_func("/ffaudio/network/radio/stalled-cleanup",
			test_stalled_radio_cleanup);
	g_test_add_func("/ffaudio/network/radio/icy-stream-save",
			test_icy_stream_save);
}
