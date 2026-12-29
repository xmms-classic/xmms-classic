#include <glib.h>
#include <gmodule.h>
#include <math.h>

#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "xmms/input_eq_db.h"
#include "xmms/util_dialog.h"
#include "xmms/widget.h"
#include "Input/ffaudio/equalizer.h"
#include "../Input/mpg123/mpg123.h"

#ifndef HAVE_VORBIS_PLUGIN
gboolean util_dialog_keypress_cb(GtkWidget *w, WidgetEvent *event,
				 gpointer data)
{
	(void)w;
	(void)event;
	(void)data;
	return FALSE;
}

void widget_connect_key(GtkWidget *widget, WidgetEventReturnCb cb,
			gpointer data)
{
	(void)widget;
	(void)cb;
	(void)data;
}
#endif

#define BAND_RATE 48000
#define BAND_FRAMES (BAND_RATE)
#define BAND_AMPLITUDE 0.05

static InputCapture *gate_capture;
static gint gate_open;

static int gate_buffer_free(void)
{
	g_atomic_int_inc(&gate_capture->polls);
	return g_atomic_int_get(&gate_open) ? (1 << 30) : 0;
}

static void set_band(InputPlugin *plugin, const char *module, int band,
		     float db)
{
	gfloat bands[XMMS_INPUT_EQ_DB_BANDS] = { 0 };
	GModule *mod = g_module_open(module, G_MODULE_BIND_LOCAL);

	g_assert_nonnull(mod);
	plugin->handle = mod;
	bands[band] = db;
	g_assert_true(input_plugin_set_eq_db(plugin, TRUE, 0.0f, bands));
	plugin->handle = NULL;
	g_module_close(mod);
}

static GByteArray *render_pcm(const char *module, const char *path, int band,
			      float db)
{
	InputCapture capture;
	InputPlugin *plugin = input_harness_open(module, &capture);
	OutputPlugin gate = *plugin->output;

	gate.buffer_free = gate_buffer_free;
	gate_capture = &capture;
	g_atomic_int_set(&gate_open, band < 0);
	plugin->output = &gate;
	plugin->play_file((char *)path);
	if (band >= 0)
	{
		input_harness_wait_for(&capture.polls, 1, "decoder wait");
		set_band(plugin, module, band, db);
		g_atomic_int_set(&gate_open, 1);
	}
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	GByteArray *pcm = g_byte_array_ref(capture.pcm);

	input_harness_close();
	return pcm;
}

static double tail_rms(const GByteArray *pcm)
{
	const gint16 *samples = (const gint16 *)pcm->data;
	guint count = pcm->len / sizeof(gint16);
	guint start = count / 2;
	double sum = 0.0;

	g_assert_cmpuint(count, >, 0);
	for (guint i = start; i < count; i++)
		sum += (double)samples[i] * samples[i];
	return sqrt(sum / (count - start));
}

static gchar *encode_tone(AudioFixtureContext *ctx, const char *name,
			  double hz, gboolean mp3)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(
		BAND_RATE, BAND_FRAMES, 2, hz);
	GError *error = NULL;
	gchar *path;

	spec.channel[0].amplitude = BAND_AMPLITUDE;
	spec.channel[1].wave = AUDIO_FIXTURE_TONE;
	spec.channel[1].frequency = hz;
	spec.channel[1].amplitude = BAND_AMPLITUDE;
	if (mp3)
		path = audio_fixture_encode_custom(
			ctx, &spec, name, "libmp3lame",
			"-c:a libmp3lame -b:a 192k -f mp3", NULL, &error);
	else
		path = audio_fixture_encode_custom(
			ctx, &spec, name, "pcm_s16le",
			"-ac 2 -c:a pcm_s16le -f wav", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	return path;
}

static void check_bands(const char *label, const char *module, gboolean mp3,
			const double *hz, double tolerance_db)
{
	static const float gains[] = { -12.0f, 12.0f };
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new(label);

	audio_fixture_begin_case(ctx, "tones");
	for (int band = 0; band < 10; band++)
	{
		g_autofree gchar *name = g_strdup_printf(
			"%s-band%d.%s", mp3 ? "mp3" : "wav", band,
			mp3 ? "mp3" : "wav");
		gchar *path = encode_tone(ctx, name, hz[band], mp3);
		g_autoptr(GByteArray) plain = render_pcm(module, path, -1, 0);
		double base = tail_rms(plain);

		g_assert_cmpfloat(base, >, 10.0);
		for (guint g = 0; g < G_N_ELEMENTS(gains); g++)
		{
			g_autoptr(GByteArray) eq = render_pcm(
				module, path, band, gains[g]);
			double measured = 20.0 * log10(
				tail_rms(eq) / base);

			g_test_message("%s band %d (%.2f Hz) %+.0f dB "
				       "-> %.2f dB", label, band, hz[band],
				       gains[g], measured);
			g_assert_cmpfloat(fabs(measured - gains[g]),
					  <=, tolerance_db);
		}
	}
}

static void test_ffaudio_band_output(void)
{
	check_bands("ffaudio", FFAUDIO_MODULE, FALSE,
		    ffaudio_eq_band_hz, 0.25);
}

static void test_mpg123_band_output(void)
{
	double hz[10];

	mpg123_eq_set_rate(BAND_RATE);
	mpg123_eq_get_band_hz(hz);
	check_bands("mpg123", MPG123_MODULE, TRUE, hz, 2.0);
	mpg123_eq_set_rate(0);
}

void ffaudio_register_eq_band_tests(void)
{
	g_test_add_func("/ffaudio/eq/band-output", test_ffaudio_band_output);
	g_test_add_func("/mpg123/eq/band-output", test_mpg123_band_output);
}
