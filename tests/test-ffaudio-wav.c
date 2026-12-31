#include <glib/gstdio.h>
#include <math.h>
#include <string.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

static void append_le16(GByteArray *out, guint16 value)
{
	guint8 bytes[2] = { value & 0xff, (value >> 8) & 0xff };

	g_byte_array_append(out, bytes, sizeof bytes);
}

static void append_le32(GByteArray *out, guint32 value)
{
	guint8 bytes[4] = {
		value & 0xff, (value >> 8) & 0xff,
		(value >> 16) & 0xff, (value >> 24) & 0xff
	};

	g_byte_array_append(out, bytes, sizeof bytes);
}

static void append_le64(GByteArray *out, guint64 value)
{
	for (guint i = 0; i < 8; i++)
	{
		guint8 byte = (value >> (i * 8)) & 0xff;

		g_byte_array_append(out, &byte, 1);
	}
}

static void append_bytes(GByteArray *out, const guint8 *bytes, gsize length)
{
	g_byte_array_append(out, bytes, length);
}

static gchar *write_wav(AudioFixtureContext *ctx, const char *name,
			guint16 tag, guint16 channels, guint32 rate,
			guint32 avg, guint16 block, guint16 bits,
			gboolean extensible, guint16 sub_tag,
			const guint8 *data, gsize data_len,
			guint32 declared_len)
{
	GByteArray *fmt = g_byte_array_new();
	GByteArray *file = g_byte_array_new();

	append_le16(fmt, extensible ? 0xfffe : tag);
	append_le16(fmt, channels);
	append_le32(fmt, rate);
	append_le32(fmt, avg);
	append_le16(fmt, block);
	append_le16(fmt, bits);
	if (extensible)
	{
		static const guint8 guid_tail[12] = {
			0x00, 0x00, 0x10, 0x00, 0x80, 0x00,
			0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71
		};

		append_le16(fmt, 22);
		append_le16(fmt, bits);
		append_le32(fmt, 0);
		append_le32(fmt, sub_tag);
		append_bytes(fmt, guid_tail, sizeof guid_tail);
	}
	append_bytes(file, (const guint8 *)"RIFF", 4);
	append_le32(file, 4 + 8 + fmt->len + 8 + declared_len);
	append_bytes(file, (const guint8 *)"WAVEfmt ", 8);
	append_le32(file, fmt->len);
	append_bytes(file, fmt->data, fmt->len);
	append_bytes(file, (const guint8 *)"data", 4);
	append_le32(file, declared_len);
	append_bytes(file, data, data_len);
	const char *dir = audio_fixture_case_dir(ctx);

	g_assert_nonnull(dir);
	g_autofree gchar *path = g_build_filename(dir, name, NULL);
	GError *error = NULL;

	gboolean written = g_file_set_contents(path,
		(const gchar *)file->data, file->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(fmt);
	g_byte_array_unref(file);
	return g_strdup(path);
}

static GByteArray *decode_pcm(const char *path)
{
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file((char *)path));
	plugin->play_file((char *)path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	GByteArray *pcm = g_byte_array_ref(audio.pcm);

	g_assert_cmpmem(audio.vis->data, audio.vis->len,
			audio.pcm->data, audio.pcm->len);
	input_harness_close();
	return pcm;
}

static void assert_samples(const char *label, const char *path,
			   const gint16 *expected, gsize count)
{
	GByteArray *expected_bytes = g_byte_array_sized_new(count * 2);

	for (gsize i = 0; i < count; i++)
		append_le16(expected_bytes, (guint16)expected[i]);
	g_autoptr(GByteArray) pcm = decode_pcm(path);

	if (pcm->len != expected_bytes->len ||
	    memcmp(pcm->data, expected_bytes->data, pcm->len) != 0)
		g_test_message("%s mismatch", label);
	g_assert_cmpuint(pcm->len, ==, expected_bytes->len);
	g_assert_cmpmem(pcm->data, pcm->len,
			expected_bytes->data, expected_bytes->len);
	g_byte_array_unref(expected_bytes);
}

static const guint8 pcm12_mono_data[] = {
	0x00, 0x80, 0xf0, 0x7f, 0x00, 0x00, 0x10, 0x00,
	0xf0, 0xff, 0xf0, 0x7f, 0x00, 0x80, 0x00, 0x01
};
static const guint8 pcm12_stereo_data[] = {
	0x00, 0x80, 0xf0, 0x7f, 0x10, 0x00, 0xf0, 0xff,
	0x00, 0x00, 0x00, 0x01
};
static const guint8 pcm16_data[] = {
	0x00, 0x80, 0xff, 0x7f, 0x00, 0x00, 0xd2, 0x04,
	0x2e, 0xfb, 0x10, 0x00, 0xf0, 0xff
};
static const guint8 alaw_data[] = {
	0x2a, 0xaa, 0xd5, 0xe6, 0x66, 0xd4, 0x54
};
static const guint8 mulaw_data[] = {
	0x00, 0x80, 0xff, 0xca, 0x4a, 0xfd, 0x7d
};

static void test_pcm12_samples(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wav-pcm12");

	audio_fixture_begin_case(ctx, "pcm12");
	g_autofree gchar *mono = write_wav(ctx, "pcm12.wav", 1, 1, 8000,
		16000, 2, 12, FALSE, 0, pcm12_mono_data,
		sizeof pcm12_mono_data, sizeof pcm12_mono_data);
	static const gint16 mono_expected[] = {
		-32768, 32752, 0, 16, -16, 32752, -32768, 256
	};

	assert_samples("12-bit mono", mono, mono_expected,
		       G_N_ELEMENTS(mono_expected));
	g_autofree gchar *stereo = write_wav(ctx, "pcm12-stereo.wav", 1, 2,
		8000, 32000, 4, 12, FALSE, 0, pcm12_stereo_data,
		sizeof pcm12_stereo_data, sizeof pcm12_stereo_data);
	static const gint16 stereo_expected[] = {
		-32768, 32752, 16, -16, 0, 256
	};

	assert_samples("12-bit stereo", stereo, stereo_expected,
		       G_N_ELEMENTS(stereo_expected));
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	g_autofree gchar *title = NULL;
	int length = -1;

	plugin->get_song_info(mono, &title, &length);
	g_assert_nonnull(title);
	g_assert_cmpint(length, >=, -1);
	g_assert_cmpint(length, <=, G_MAXINT);
	input_harness_close();
}

static void test_extensible(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wav-extensible");
	GByteArray *float_data = g_byte_array_new();
	static const double values[] = { -1.0, 1.0, 0.0, 0.5, -0.5, 0.25, -0.25 };

	for (gsize i = 0; i < G_N_ELEMENTS(values); i++)
	{
		float value = values[i];
		guint32 bits = 0;

		memcpy(&bits, &value, sizeof bits);
		append_le32(float_data, bits);
	}
	audio_fixture_begin_case(ctx, "extensible");
	g_autofree gchar *pcm = write_wav(ctx, "ext-pcm16.wav", 1, 1, 8000,
		16000, 2, 16, TRUE, 1, pcm16_data, sizeof pcm16_data,
		sizeof pcm16_data);
	static const gint16 pcm_expected[] = {
		-32768, 32767, 0, 1234, -1234, 16, -16
	};

	assert_samples("extensible PCM", pcm, pcm_expected,
		       G_N_ELEMENTS(pcm_expected));
	g_autofree gchar *f32 = write_wav(ctx, "ext-f32.wav", 3, 1, 8000,
		32000, 4, 32, TRUE, 3, float_data->data, float_data->len,
		float_data->len);
	static const gint16 float_expected[] = {
		-32768, 32767, 0, 16384, -16384, 8192, -8192
	};

	assert_samples("extensible float", f32, float_expected,
		       G_N_ELEMENTS(float_expected));
	g_byte_array_unref(float_data);
}

static void test_float(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wav-float");
	static const double values[] = { -1.0, 1.0, 0.0, 0.5, -0.5, 0.25, -0.25 };
	GByteArray *f32 = g_byte_array_new();
	GByteArray *f64 = g_byte_array_new();

	for (gsize i = 0; i < G_N_ELEMENTS(values); i++)
	{
		float v32 = values[i];
		guint32 b32 = 0;
		guint64 b64 = 0;
		memcpy(&b32, &v32, sizeof b32);
		memcpy(&b64, &values[i], sizeof b64);
		append_le32(f32, b32);
		append_le64(f64, b64);
	}
	audio_fixture_begin_case(ctx, "float");
	g_autofree gchar *p32 = write_wav(ctx, "f32.wav", 3, 1, 8000,
		32000, 4, 32, FALSE, 0, f32->data, f32->len, f32->len);
	g_autofree gchar *p64 = write_wav(ctx, "f64.wav", 3, 1, 8000,
		64000, 8, 64, FALSE, 0, f64->data, f64->len, f64->len);
	static const gint16 expected[] = {
		-32768, 32767, 0, 16384, -16384, 8192, -8192
	};

	assert_samples("float32", p32, expected, G_N_ELEMENTS(expected));
	assert_samples("float64", p64, expected, G_N_ELEMENTS(expected));
	g_byte_array_unref(f32);
	g_byte_array_unref(f64);
}

static void test_companded(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wav-companded");

	audio_fixture_begin_case(ctx, "companded");
	g_autofree gchar *alaw = write_wav(ctx, "alaw.wav", 6, 1, 8000,
		8000, 1, 8, FALSE, 0, alaw_data, sizeof alaw_data,
		sizeof alaw_data);
	static const gint16 alaw_expected[] = {
		-32256, 32256, 8, 1248, -1248, 24, -24
	};

	assert_samples("A-law", alaw, alaw_expected,
		       G_N_ELEMENTS(alaw_expected));
	g_autofree gchar *mulaw = write_wav(ctx, "mulaw.wav", 7, 1, 8000,
		8000, 1, 8, FALSE, 0, mulaw_data, sizeof mulaw_data,
		sizeof mulaw_data);
	static const gint16 mulaw_expected[] = {
		-32124, 32124, 0, 1244, -1244, 16, -16
	};

	assert_samples("mu-law", mulaw, mulaw_expected,
		       G_N_ELEMENTS(mulaw_expected));
}

static void test_malformed_headers(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wav-malformed");
	struct
	{
		const char *name;
		guint32 rate, avg;
		guint16 block, bits;
		guint32 declared;
		gboolean rejected;
	} cases[] = {
		{ "huge-data.wav", 8000, 16000, 2, 16, 0xfffffff0u, TRUE },
		{ "zero-rate.wav", 0, 0, 2, 16, sizeof pcm16_data, TRUE },
		{ "huge-rate.wav", 0xffffffffu, 0xfffffffeu, 2, 16,
		  sizeof pcm16_data, TRUE },
		{ "huge-average.wav", 8000, 0xffffffffu, 2, 16,
		  sizeof pcm16_data, FALSE },
	};

	audio_fixture_begin_case(ctx, "malformed");
	for (gsize i = 0; i < G_N_ELEMENTS(cases); i++)
	{
		g_autofree gchar *path = write_wav(ctx, cases[i].name, 1, 1,
			cases[i].rate, cases[i].avg, cases[i].block,
			cases[i].bits, FALSE, 0, pcm16_data,
			sizeof pcm16_data, cases[i].declared);
		InputCapture audio;
		InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
		gboolean ours = plugin->is_our_file(path);
		gchar *title = NULL;
		int length = 123;

		plugin->get_song_info(path, &title, &length);
		if (cases[i].rejected)
		{
			g_assert_false(ours);
			g_assert_null(title);
			g_assert_cmpint(length, ==, -1);
			plugin->play_file(path);
			g_assert_cmpint(plugin->get_time(), ==, -1);
			plugin->stop();
			g_assert_cmpint(audio.opens, ==, 0);
		}
		else
		{
			g_assert_true(ours);
			g_assert_nonnull(title);
			g_assert_cmpint(length, >=, -1);
			g_assert_cmpint(length, <=, G_MAXINT);
			plugin->play_file(path);
			g_assert_cmpint(input_harness_wait_end(), ==, -1);
			plugin->stop();
			g_assert_cmpint(audio.length, >=, -1);
			g_assert_cmpint(audio.length, <=, G_MAXINT);
			g_assert_cmpint(audio.bitrate, >=, -1);
			g_assert_cmpint(audio.bitrate, <=, G_MAXINT);
			g_assert_cmpint(audio.opens, ==, 1);
		}
		g_free(title);
		input_harness_close();
	}
}

static double pcm_rms(const GByteArray *pcm)
{
	const gint16 *samples = (const gint16 *)pcm->data;
	guint count = pcm->len / sizeof(gint16);
	double sum = 0.0;

	for (guint i = 200; i < count; i++)
		sum += (double)samples[i] * samples[i];
	return sqrt(sum / (count - 200));
}

static void test_eq_bypass_and_curve(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wav-eq");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 24000, 1,
						       1000.0);

	spec.channel[0].amplitude = 0.05;
	audio_fixture_begin_case(ctx, "eq");
	g_autofree gchar *path = audio_fixture_encode_custom(ctx, &spec,
		"tone.wav", "pcm_s16le", "-ac 1 -c:a pcm_s16le -f wav",
		NULL, &error);
	float bands[10] = { 0 };

	g_assert_no_error(error);
	g_assert_nonnull(path);
	InputCapture plain_capture;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE,
						 &plain_capture);

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_autoptr(GByteArray) plain =
		g_byte_array_ref(plain_capture.pcm);
	input_harness_close();

	InputCapture bypass_capture;
	plugin = input_harness_open(FFAUDIO_MODULE, &bypass_capture);
	plugin->set_eq(FALSE, 10.0f, bands);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_autoptr(GByteArray) bypass =
		g_byte_array_ref(bypass_capture.pcm);
	input_harness_close();
	g_assert_cmpuint(bypass->len, ==, plain->len);
	g_assert_cmpmem(bypass->data, bypass->len, plain->data, plain->len);

	InputCapture eq_capture;
	plugin = input_harness_open(FFAUDIO_MODULE, &eq_capture);
	bands[5] = 10.0f;
	plugin->set_eq(TRUE, 0.0f, bands);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_autoptr(GByteArray) boosted = g_byte_array_ref(eq_capture.pcm);
	input_harness_close();
	g_assert_cmpuint(boosted->len, ==, plain->len);
	double ratio = pcm_rms(boosted) / pcm_rms(plain);

	g_test_message("WAV equalizer migrated curve ratio %.4f", ratio);
	g_assert_cmpfloat(fabs(ratio - 2.0), <=, 0.02);
}

void ffaudio_register_wav_tests(void)
{
	g_test_add_func("/ffaudio/wav/pcm12-samples", test_pcm12_samples);
	g_test_add_func("/ffaudio/wav/extensible", test_extensible);
	g_test_add_func("/ffaudio/wav/float", test_float);
	g_test_add_func("/ffaudio/wav/companded", test_companded);
	g_test_add_func("/ffaudio/wav/malformed-header", test_malformed_headers);
	g_test_add_func("/ffaudio/wav/eq-bypass-migrated-curve",
			test_eq_bypass_and_curve);
}
