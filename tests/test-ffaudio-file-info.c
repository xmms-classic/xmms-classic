#include <locale.h>
#include <stdio.h>
#include <string.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "Input/file-info.h"
#include "file-info-dialog-test.h"
void ffaudio_test_assert_tagged_mp3(GtkWidget *dialog);
void ffaudio_register_mp3_file_info_test(void);

static gchar *make_aac(AudioFixtureContext *ctx, const char *name,
		       const char *options, gboolean tagged, GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 3 * 48000, 1,
						       440.0);
	return audio_fixture_encode_custom(
		ctx, &spec, name, "aac", options,
		tagged ? ffaudio_fixture_flac_tags : NULL, error);
}

static gchar *make_flac(AudioFixtureContext *ctx, const char *name,
			guint channels, gboolean tagged, GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 3 * 48000,
						       channels, 440.0);
	return ffaudio_fixture_encode_flac(ctx, &spec, name,
					   tagged ? ffaudio_fixture_flac_tags : NULL,
					   error);
}

static void assert_untagged(GtkWidget *dialog)
{
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "title"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "comment"), ==, "");
}

static void assert_tagged(GtkWidget *dialog)
{
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "Trio");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==,
			"Weather People");
	g_assert_cmpstr(input_harness_info_field(dialog, "title"), ==, "Rain");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==, "Weather");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "2");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "3");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==,
			"2025-04-12");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "Jazz");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==,
			"Frédéric Chopin");
	g_assert_cmpstr(input_harness_info_field(dialog, "comment"), ==, "Live");
}

static void assert_bitrate_known(GtkWidget *dialog)
{
	const gchar *text = input_harness_info_field(dialog, "bitrate");
	int kbps = 0;
	int matched = sscanf(text, "%d kbps", &kbps);
	g_assert_cmpint(matched, ==, 1);
	g_assert_cmpint(kbps, >, 0);
}

static void test_flac(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info");
	GError *error = NULL;
	audio_fixture_begin_case(ctx, "tagged");
	g_autofree gchar *path = make_flac(ctx, "tagged.flac", 2, TRUE, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *plain = make_flac(ctx, "plain.flac", 1, FALSE, &error);
	g_assert_no_error(error);
	g_assert_nonnull(plain);
	AudioFixturePcm fallback_spec = audio_fixture_tone_clip(
		48000, 48000, 1, 440.0);
	g_autofree gchar *fallback = ffaudio_fixture_encode_flac(
		ctx, &fallback_spec, "fallback.flac",
		"-metadata 'album_artist=Solo Artist' -metadata disc=1",
		&error);
	g_assert_no_error(error);
	g_assert_nonnull(fallback);
	gsize before_length = 0, after_length = 0;
	g_autofree gchar *before = NULL;
	gboolean read = g_file_get_contents(path, &before, &before_length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	InputCapture audio;
	input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(path);
	g_assert_true(input_harness_info_readonly(dialog));
	g_assert_cmpstr(input_harness_info_field(dialog, "filename"), ==, path);
	assert_tagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Stereo");
	input_harness_close_file_info(dialog);
	dialog = input_harness_file_info(plain);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_untagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);
	dialog = input_harness_file_info(fallback);
	g_assert_true(input_harness_info_readonly(dialog));
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==,
			"Solo Artist");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==,
			"Solo Artist");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "1");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==, "");
	input_harness_close_file_info(dialog);
	g_autofree gchar *after = NULL;

	read = g_file_get_contents(path, &after, &after_length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(after_length, ==, before_length);
	g_assert_cmpmem(after, after_length, before, before_length);
	input_harness_close();
}

static void test_aac(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-aac");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "aac");
	g_autofree gchar *tagged = make_aac(
		ctx, "tagged.m4a", "-c:a aac -f ipod", TRUE, &error);
	g_assert_no_error(error);
	g_autofree gchar *plain = make_aac(
		ctx, "plain.m4a", "-c:a aac -f ipod", FALSE, &error);
	g_assert_no_error(error);
	AudioFixturePcm stereo = audio_fixture_tone_clip(48000, 3 * 48000, 2,
							 440.0);
	g_autofree gchar *alac = audio_fixture_encode_custom(
		ctx, &stereo, "lossless.m4a", "alac", "-c:a alac -f ipod",
		ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *adts = audio_fixture_encode_custom(
		ctx, &stereo, "plain.aac", "aac", "-ac 1 -c:a aac -f adts",
		NULL, &error);
	g_assert_no_error(error);
	InputCapture audio;

	input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(tagged);

	g_assert_true(input_harness_info_readonly(dialog));
	assert_tagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(plain);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_untagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(alac);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_tagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Stereo");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(adts);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_untagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);
	input_harness_close();
}

static GtkWidget *find_info_dialog(void)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *dialog = NULL;

	for (GList *node = windows; node; node = node->next)
		if (g_strcmp0(gtk_widget_get_name(GTK_WIDGET(node->data)),
			      "file-info") == 0)
		{
			dialog = GTK_WIDGET(node->data);
			break;
		}
	g_list_free(windows);
	return dialog;
}

static gsize find_box(const char *data, gsize length, const char *type)
{
	for (gsize i = 4; i + 4 <= length; i++)
		if (!memcmp(data + i, type, 4))
			return i;
	g_assert_not_reached();
	return 0;
}

static void put_be32(guint8 *p, guint32 value)
{
	p[0] = value >> 24;
	p[1] = (value >> 16) & 0xff;
	p[2] = (value >> 8) & 0xff;
	p[3] = value & 0xff;
}

static void test_malformed(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-malformed");
	GError *error = NULL;
	CodecFileInfo bogus = {
		.duration_ms = G_MAXINT64,
		.bitrate_bps = G_MAXINT64,
		.sample_rate = 48000,
		.channels = 1,
	};

	audio_fixture_begin_case(ctx, "malformed");
	codec_file_info_box("bad.m4a", &bogus);
	GtkWidget *dialog = find_info_dialog();

	g_assert_nonnull(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	input_harness_close_file_info(dialog);
	bogus.duration_ms = G_MAXINT + 1LL;
	bogus.bitrate_bps = G_MAXINT + 1LL;
	codec_file_info_box("bad.m4a", &bogus);
	dialog = find_info_dialog();
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==, "N/A");
	input_harness_close_file_info(dialog);
	bogus.duration_ms = 0;
	bogus.bitrate_bps = 0;
	codec_file_info_box("bad.m4a", &bogus);
	dialog = find_info_dialog();
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==, "N/A");
	input_harness_close_file_info(dialog);
	bogus.duration_ms = -1;
	bogus.bitrate_bps = -1;
	codec_file_info_box("bad.m4a", &bogus);
	dialog = find_info_dialog();
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==, "N/A");
	input_harness_close_file_info(dialog);

	g_autofree gchar *clean = make_aac(
		ctx, "clean.m4a", "-c:a aac -f ipod", TRUE, &error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	gsize mdhd = find_box(data, length, "mdhd");

	put_be32((guint8 *)data + mdhd + 16, 0x7fffffff);
	put_be32((guint8 *)data + mdhd + 20, 1);
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), "huge-bitrate.m4a", NULL);

	gboolean written = g_file_set_contents(path, data, length, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	InputCapture audio;

	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	dialog = input_harness_file_info(path);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==, "N/A");
	input_harness_close_file_info(dialog);
	g_autofree gchar *title = NULL;
	int length_ms = 0;

	plugin->get_song_info(path, &title, &length_ms);
	g_assert_cmpint(length_ms, ==, -1);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.length, ==, -1);
	g_assert_cmpint(audio.bitrate, ==, -1);
	static const guint8 huge_wav[] = {
		'R', 'I', 'F', 'F', 0x24, 0, 0, 0, 'W', 'A', 'V', 'E',
		'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
		0x40, 0x1f, 0, 0, 0x80, 0x3e, 0, 0, 2, 0, 16, 0,
		'd', 'a', 't', 'a', 0xf0, 0xff, 0xff, 0xff, 0, 0, 0, 0
	};
	static const guint8 zero_rate_wav[] = {
		'R', 'I', 'F', 'F', 0x24, 0, 0, 0, 'W', 'A', 'V', 'E',
		'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 16, 0,
		'd', 'a', 't', 'a', 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
	};
	const struct { const char *name; const guint8 *data; gsize len; } wavs[] = {
		{ "huge-data.wav", huge_wav, sizeof huge_wav },
		{ "zero-rate.wav", zero_rate_wav, sizeof zero_rate_wav },
	};

	for (gsize i = 0; i < G_N_ELEMENTS(wavs); i++)
	{
		g_autofree gchar *wav_path = g_build_filename(
			audio_fixture_case_dir(ctx), wavs[i].name, NULL);

		gboolean written = g_file_set_contents(wav_path,
			(const gchar *)wavs[i].data, wavs[i].len, &error);

		g_assert_true(written);
		g_assert_no_error(error);
		dialog = input_harness_file_info(wav_path);
		g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "N/A");
		g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==, "N/A");
		g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "N/A");
		g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "N/A");
		input_harness_close_file_info(dialog);
	}
	input_harness_close();
}


static void test_mp3_vorbis(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-mp3-vorbis");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "formats");
	g_autofree gchar *mp3 = ffaudio_fixture_encode_mp3(
		ctx, &spec, "tagged.mp3", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *vorbis = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "tagged.ogg", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *plain = audio_fixture_encode_custom(
		ctx, &spec, "plain.ogg", "libvorbis", "-c:a libvorbis -f ogg",
		NULL, &error);
	g_assert_no_error(error);
	g_autofree gchar *opus = ffaudio_fixture_encode_opus(
		ctx, &spec, "tagged.opus", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *plain_opus = ffaudio_fixture_encode_opus(
		ctx, &spec, "plain.opus", NULL, &error);
	g_assert_no_error(error);
	g_autofree gchar *mp3_data = NULL;
	gsize mp3_length = 0;
	gboolean read = g_file_get_contents(mp3, &mp3_data, &mp3_length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	gsize mp3_offset = 10;
	if (!strncmp(mp3_data, "ID3", 3))
		mp3_offset += ((guint8)mp3_data[6] << 21) |
			      ((guint8)mp3_data[7] << 14) |
			      ((guint8)mp3_data[8] << 7) | (guint8)mp3_data[9];
	g_assert_cmpuint(mp3_length, >, mp3_offset + 4);
	mp3_data[mp3_offset] = 0;
	mp3_data[mp3_offset + 1] &= 0x1f;
	g_autofree gchar *bad_mp3 = g_build_filename(
		audio_fixture_case_dir(ctx), "malformed.mp3", NULL);
	gboolean written = g_file_set_contents(bad_mp3, mp3_data, mp3_length,
					       &error);
	g_assert_true(written);
	g_assert_no_error(error);
	g_autofree gchar *ogg_data = NULL;
	gsize ogg_length = 0;
	read = g_file_get_contents(vorbis, &ogg_data, &ogg_length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(ogg_length, >, 64);
	g_autofree gchar *bad_ogg = g_build_filename(
		audio_fixture_case_dir(ctx), "malformed.ogg", NULL);
	written = g_file_set_contents(bad_ogg, ogg_data, 64, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(mp3);
	ffaudio_test_assert_tagged_mp3(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:01");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);
#ifdef HAVE_VORBIS_EDITOR
	plugin->file_info_box(vorbis);
	dialog = file_info_test_find_window("vorbis-file-info");
	g_assert_nonnull(dialog);
	g_assert_true(file_info_test_wait_idle(dialog));
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-title"),
			==, "Rain");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-artist"),
			==, "Trio");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-album"),
			==, "Weather");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-track"),
			==, "3");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-comment"),
			==, "Live");
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(file_info_test_find_window("vorbis-file-info"));

	plugin->file_info_box(plain);
	dialog = file_info_test_find_window("vorbis-file-info");
	g_assert_nonnull(dialog);
	g_assert_true(file_info_test_wait_idle(dialog));
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-title"),
			==, "");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-artist"),
			==, "");
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(file_info_test_find_window("vorbis-file-info"));
#else
	dialog = input_harness_file_info(vorbis);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_tagged(dialog);
	input_harness_close_file_info(dialog);
	dialog = input_harness_file_info(plain);
	assert_untagged(dialog);
	input_harness_close_file_info(dialog);
#endif

	dialog = input_harness_file_info(opus);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_tagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:01");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(plain_opus);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_untagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:01");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	input_harness_close_file_info(dialog);
	dialog = input_harness_file_info(bad_mp3);
	g_assert_true(GTK_IS_EDITABLE(file_info_test_find_named(dialog,
		"file-info-title")));
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:01");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);
	dialog = input_harness_file_info(bad_ogg);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "N/A");
	assert_untagged(dialog);
	input_harness_close_file_info(dialog);
	input_harness_close();
}

void ffaudio_register_wma_file_info_tests(void);
int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	ffaudio_vorbis_config_dir();
	ffaudio_register_ape_file_info_test();
	g_test_add_func("/ffaudio-file-info/flac", test_flac);
	g_test_add_func("/ffaudio-file-info/aac", test_aac);
	g_test_add_func("/ffaudio-file-info/malformed", test_malformed);
	g_test_add_func("/ffaudio-file-info/mp3-vorbis", test_mp3_vorbis);
	ffaudio_register_mp3_file_info_test();
	ffaudio_register_wma_file_info_tests();
	return g_test_run();
}
