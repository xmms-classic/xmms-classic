#include <glib/gstdio.h>
#include <libxmms/configfile.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "xmms/util_dialog.h"
#include "xmms/widget.h"

static AudioFixturePcm legacy_quiet_tone(guint frames)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);

	spec.channel[0].amplitude = 0.25;
	return spec;
}

#ifdef HAVE_VORBIS_PLUGIN
gboolean util_dialog_keypress_cb(GtkWidget *w, WidgetEvent *event,
				 gpointer data)
{
	(void) w;
	(void) event;
	(void) data;
	return FALSE;
}

void widget_connect_key(GtkWidget *widget, WidgetEventReturnCb cb,
			gpointer data)
{
	(void) widget;
	(void) cb;
	(void) data;
}

static int module_peak(const char *module, const char *path)
{
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(module, &audio);

	plugin->play_file((char *)path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	int peak = ffaudio_peak_of(audio.pcm);

	g_assert_cmpint(peak, >, 0);
	input_harness_close();
	return peak;
}

static void test_replaygain_legacy_parity(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-legacy");
	GError *error = NULL;
	const guint frames = 48000;
	AudioFixturePcm spec = legacy_quiet_tone(frames);

	audio_fixture_begin_case(ctx, "rg-legacy-parity");
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "parity.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB' "
		"-metadata replaygain_track_peak=0.6",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	ffaudio_rg_clear();
	int legacy_base = module_peak(VORBIS_MODULE, path);
	int ffaudio_base = module_peak(FFAUDIO_MODULE, path);
	struct
	{
		gboolean gain;
		gboolean anticlip;
		gboolean booster;
	} cases[] = {
		{ TRUE, FALSE, FALSE },
		{ TRUE, TRUE, FALSE },
		{ TRUE, FALSE, TRUE },
		{ TRUE, TRUE, TRUE },
	};

	for (gsize i = 0; i < G_N_ELEMENTS(cases); i++)
	{
		ffaudio_rg_write(cases[i].gain, 0, cases[i].anticlip,
				 cases[i].booster);
		int legacy_peak = module_peak(VORBIS_MODULE, path);
		int ffaudio_peak = module_peak(FFAUDIO_MODULE, path);
		double legacy_ratio = (double)legacy_peak / legacy_base;
		double ffaudio_ratio = (double)ffaudio_peak / ffaudio_base;

		g_test_message("legacy %d/%d = %.4f, ffaudio %d/%d = %.4f",
			       legacy_peak, legacy_base, legacy_ratio,
			       ffaudio_peak, ffaudio_base, ffaudio_ratio);
		g_assert_cmpfloat(fabs(legacy_ratio - ffaudio_ratio), <=, 0.05);
	}
	ffaudio_rg_clear();
}
#endif

void ffaudio_register_replaygain_legacy_tests(void)
{
#ifdef HAVE_VORBIS_PLUGIN
	g_test_add_func("/ffaudio/vorbis/replaygain-legacy-parity",
			test_replaygain_legacy_parity);
#endif
}
