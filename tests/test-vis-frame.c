#include "vis-trace-check.h"
#include <string.h>
#include "../xmms/vis_frame.h"

static gchar *path;

static void fill_stereo(gint16 data[2][VIS_FRAME_PCM_SAMPLES])
{
	gint i;

	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		data[0][i] = (gint16) (i * 2);
		data[1][i] = (gint16) (i * 2 + 100);
	}
}

static void fill_sine(gint16 data[2][VIS_FRAME_PCM_SAMPLES])
{
	gint i;

	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		gint16 sample = (i & 1) ? 12000 : -12000;

		data[0][i] = sample;
		data[1][i] = sample;
	}
}

static void test_no_frame_means_zero_buffers(void)
{
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];

	memset(pcm, 0x5a, sizeof (pcm));
	memset(freq, 0x5a, sizeof (freq));

	vis_frame_clear();
	g_assert_false(vis_frame_available());
	vis_frame_compute(TRUE, 1, TRUE, 1, pcm, freq);
	g_assert_cmpint(pcm[0][0], ==, 0);
	g_assert_cmpint(pcm[1][VIS_FRAME_PCM_SAMPLES - 1], ==, 0);
	g_assert_cmpint(freq[0][0], ==, 0);
	g_assert_cmpint(freq[1][VIS_FRAME_FREQ_BINS - 1], ==, 0);
}

static void test_mono_pcm_averages_the_channels(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];
	gint i;

	fill_stereo(source);
	vis_frame_capture(source, 2);
	vis_trace_check(path, "vis.audio-arrival", "vis.capture");
	g_assert_true(vis_frame_available());
	vis_frame_compute(TRUE, 1, FALSE, 0, pcm, freq);

	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		g_assert_cmpint(pcm[0][i], ==, (source[0][i] + source[1][i]) >> 1);
		g_assert_cmpint(pcm[1][i], ==, 0);
	}
	for (i = 0; i < VIS_FRAME_FREQ_BINS; i++)
		g_assert_cmpint(freq[0][i], ==, 0);
}

static void test_stereo_pcm_copies_each_channel(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];

	fill_stereo(source);
	vis_frame_capture(source, 2);
	vis_frame_compute(TRUE, 2, FALSE, 0, pcm, freq);

	g_assert_cmpmem(pcm[0], sizeof (source[0]), source[0], sizeof (source[0]));
	g_assert_cmpmem(pcm[1], sizeof (source[1]), source[1], sizeof (source[1]));
}

static void test_freq_mirrors_mono_and_stereo_for_identical_channels(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 mono_freq[2][VIS_FRAME_FREQ_BINS];
	gint16 stereo_freq[2][VIS_FRAME_FREQ_BINS];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint i;
	gboolean any_energy = FALSE;

	fill_sine(source);
	vis_frame_capture(source, 2);
	vis_frame_compute(FALSE, 0, TRUE, 1, pcm, mono_freq);
	vis_frame_compute(FALSE, 0, TRUE, 2, pcm, stereo_freq);

	g_assert_cmpmem(mono_freq[0], sizeof (mono_freq[0]),
			stereo_freq[0], sizeof (stereo_freq[0]));
	g_assert_cmpmem(stereo_freq[0], sizeof (stereo_freq[0]),
			stereo_freq[1], sizeof (stereo_freq[1]));
	for (i = 0; i < VIS_FRAME_FREQ_BINS; i++)
		if (mono_freq[0][i] != 0)
			any_energy = TRUE;
	g_assert_true(any_energy);
}

static void test_mono_source_feeds_both_stereo_rows(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];
	gint i;

	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		source[0][i] = (gint16) (i * 3);
		source[1][i] = 0;
	}
	vis_frame_capture(source, 1);
	vis_frame_compute(TRUE, 2, FALSE, 0, pcm, freq);
	g_assert_cmpmem(pcm[0], sizeof (source[0]), source[0], sizeof (source[0]));
	g_assert_cmpmem(pcm[1], sizeof (source[0]), source[0], sizeof (source[0]));
}

static void test_title_revision(void)
{
	gchar title[64];
	guint16 revision;

	vis_frame_set_title("Jólin");
	revision = vis_frame_read_title(1, title, sizeof (title));
	g_assert_cmpuint(revision, >, 1);
	g_assert_cmpstr(title, ==, "Jólin");
	vis_frame_set_title("Jólin");
	title[0] = 0;
	g_assert_cmpuint(vis_frame_read_title(revision, title, sizeof (title)), ==, revision);
	g_assert_cmpstr(title, ==, "");
	vis_frame_set_title("New stream metadata");
	revision = vis_frame_read_title(revision, title, sizeof (title));
	g_assert_cmpstr(title, ==, "New stream metadata");
	vis_frame_set_title(NULL);
	g_assert_cmpuint(vis_frame_read_title(revision, title, sizeof (title)), !=, revision);
	g_assert_cmpstr(title, ==, "");
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_autofree gchar *dir = g_dir_make_tmp("vis-trace-XXXXXX", NULL);
	g_assert_nonnull(dir);
	path = vis_trace_setup(dir, TRUE);
	g_test_add_func("/vis-frame/title-revision", test_title_revision);
	g_test_add_func("/vis-frame/no-frame-zero", test_no_frame_means_zero_buffers);
	g_test_add_func("/vis-frame/mono-pcm", test_mono_pcm_averages_the_channels);
	g_test_add_func("/vis-frame/stereo-pcm", test_stereo_pcm_copies_each_channel);
	g_test_add_func("/vis-frame/freq-identical",
			test_freq_mirrors_mono_and_stereo_for_identical_channels);
	g_test_add_func("/vis-frame/mono-source",
			test_mono_source_feeds_both_stereo_rows);
	int result = g_test_run();
	g_unlink(path);
	g_free(path);
	g_rmdir(dir);
	return result;
}
