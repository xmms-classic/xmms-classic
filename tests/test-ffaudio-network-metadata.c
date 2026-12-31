#include "ffaudio-network-internal.h"

typedef struct
{
	GPtrArray *titles;
} MetadataLog;

static void record_title(gpointer data, const gchar *title)
{
	MetadataLog *log = data;

	g_ptr_array_add(log->titles, g_strdup(title));
}

static GByteArray *metadata_block(const char *text)
{
	gsize text_len = text ? strlen(text) : 0;
	gsize padded = ((text_len + 15) / 16) * 16;
	GByteArray *block = g_byte_array_new();
	guint8 length = (guint8) (padded / 16);

	g_assert_cmpuint(padded / 16, <=, 255);
	g_byte_array_append(block, &length, 1);
	if (padded > 0)
	{
		guint8 *zero = g_malloc0(padded);

		memcpy(zero, text, text_len);
		g_byte_array_append(block, zero, padded);
		g_free(zero);
	}
	return block;
}

static GByteArray *icy_channel(const guint8 *audio, gsize len, guint metaint,
			       const char *const *blocks, guint block_count)
{
	GByteArray *out = g_byte_array_new();
	gsize pos = 0;
	guint used = 0;

	while (pos < len)
	{
		gsize chunk = MIN((gsize) metaint, len - pos);

		g_byte_array_append(out, audio + pos, chunk);
		pos += chunk;
		if (pos >= len)
			break;
		GByteArray *block = metadata_block(used < block_count ?
						   blocks[used++] : NULL);

		g_byte_array_append(out, block->data, block->len);
		g_byte_array_unref(block);
	}
	return out;
}

static gboolean has_title(const GPtrArray *titles, const char *title)
{
	for (guint i = 0; i < titles->len; i++)
		if (g_strcmp0(g_ptr_array_index(titles, i), title) == 0)
			return TRUE;
	return FALSE;
}

static void test_icy_malformed_metadata(void)
{
	GByteArray *wav = ffaudio_network_wav(24000, 1);
	const char *blocks[] = {
		"StreamUrl='radio'",
		"StreamUrl='radio';StreamTitle='After Url';",
		"StreamTitle='No Semicolon'",
		"StreamUrl='radio'",
		"StreamUrl='radio';",
		"StreamTitle='Last';StreamUrl='radio'",
	};
	GByteArray *body = icy_channel(wav->data, wav->len, 2048, blocks,
				       G_N_ELEMENTS(blocks));
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 2048,
		.icy_name = "Malformed Radio",
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/malformed",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	MetadataLog log = {
		.titles = g_ptr_array_new_with_free_func(g_free),
	};
	FfHttpStream *stream = NULL;

	http.metadata_callback = record_title;
	http.metadata_userdata = &log;
	g_assert_cmpint(ff_http_stream_open(url, &http, NULL, &stream), ==, 0);
	GByteArray *read = g_byte_array_new();
	guint8 buffer[1024];
	int ret;

	while ((ret = ff_http_stream_read(stream, buffer, sizeof buffer)) > 0)
		g_byte_array_append(read, buffer, (guint) ret);
	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpuint(read->len, ==, wav->len);
	g_assert_cmpmem(read->data, read->len, wav->data, wav->len);
	g_assert_true(has_title(log.titles, "Malformed Radio"));
	g_assert_true(has_title(log.titles, "After Url"));
	g_assert_true(has_title(log.titles, "No Semicolon"));
	g_assert_true(has_title(log.titles, "Last"));
	g_assert_cmpstr(g_ptr_array_index(log.titles, log.titles->len - 1),
			==, "Last");
	ff_http_stream_destroy(stream);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_ptr_array_unref(log.titles);
	g_byte_array_unref(read);
	g_byte_array_unref(body);
	g_byte_array_unref(wav);
	g_free(url);
}

void ffaudio_register_network_metadata_tests(void)
{
	g_test_add_func("/ffaudio/network/radio/icy-malformed-metadata",
			test_icy_malformed_metadata);
}
