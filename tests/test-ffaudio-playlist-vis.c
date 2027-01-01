#include <glib.h>
#include "ffaudio-playlist-test.h"
#include "vis_frame.h"

static void test_input_vis_capture_gating_and_native_s16(void)
{
	gint16 interleaved[2 * VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0, length = 0;
	gint i;

	vis_frame_reset_capture_state();
	vis_frame_clear();
	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		interleaved[i * 2] = (gint16) (i * 3);
		interleaved[i * 2 + 1] = (gint16) (-i * 3);
	}
	input_add_vis_pcm(100, FMT_S16_NE, 2, sizeof (interleaved),
			  interleaved);
	g_assert_false(vis_frame_select_copy(100, pcm, &nch, &length));

	vis_frame_set_inprocess_consumer(TRUE);
	input_add_vis_pcm(100, FMT_S16_NE, 2, sizeof (interleaved),
			  interleaved);
	g_assert_true(vis_frame_select_copy(100, pcm, &nch, &length));
	g_assert_cmpint(nch, ==, 2);
	g_assert_cmpint(length, ==, VIS_FRAME_PCM_SAMPLES);
	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		g_assert_cmpint(pcm[0][i], ==, interleaved[i * 2]);
		g_assert_cmpint(pcm[1][i], ==, interleaved[i * 2 + 1]);
	}

	vis_frame_reset_capture_state();
	vis_frame_clear();
	vis_frame_request_formats(&(VisFormatRequest){ TRUE, 2, FALSE, 0 });
	input_add_vis_pcm(200, FMT_S16_NE, 2, 6 * sizeof (gint16),
			  interleaved);
	g_assert_true(vis_frame_select_copy(200, pcm, &nch, &length));
	g_assert_cmpint(nch, ==, 2);
	g_assert_cmpint(length, ==, 3);
	g_assert_cmpint(pcm[0][0], ==, interleaved[0]);
	g_assert_cmpint(pcm[1][2], ==, interleaved[5]);
	g_assert_cmpint(pcm[0][3], ==, 0);
	g_assert_cmpint(pcm[1][3], ==, 0);

	vis_frame_reset_capture_state();
	vis_frame_clear();
	vis_frame_set_stream_clients(1);
	{
		guint8 bytes[4] = { 0, 128, 255, 128 };

		input_add_vis_pcm(300, FMT_U8, 1, sizeof (bytes), bytes);
	}
	g_assert_true(vis_frame_select_copy(300, pcm, &nch, &length));
	g_assert_cmpint(nch, ==, 1);
	g_assert_cmpint(length, ==, 4);
	g_assert_cmpint(pcm[0][0], ==, -32768);
	g_assert_cmpint(pcm[0][1], ==, 0);
	g_assert_cmpint(pcm[0][2], ==, 32512);
	g_assert_cmpint(pcm[0][3], ==, 0);
	vis_frame_reset_capture_state();
	vis_frame_clear();
}

void playlist_ffaudio_vis_register_tests(void)
{
	g_test_add_func("/ffaudio-playlist/vis-capture-gating-native-s16",
			test_input_vis_capture_gating_and_native_s16);
}
