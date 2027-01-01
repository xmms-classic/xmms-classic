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

static void fill_marker(gint16 data[2][VIS_FRAME_PCM_SAMPLES], gint16 value)
{
	gint i;

	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		data[0][i] = value;
		data[1][i] = (gint16) (value + 1);
	}
}

static void select_marker(gint time_ms,
			  gint16 pcm[2][VIS_FRAME_PCM_SAMPLES])
{
	gint16 freq[2][VIS_FRAME_FREQ_BINS];

	g_assert_true(vis_frame_select(time_ms));
	g_assert_true(vis_frame_available());
	vis_frame_compute(TRUE, 2, FALSE, 0, pcm, freq);
}

static void test_ring_selects_newest_due_frame(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];
	gint nch = 0, length = 0;

	vis_frame_clear();
	fill_marker(source, 10);
	vis_frame_push(100, source, 2, 400);
	fill_marker(source, 20);
	vis_frame_push(110, source, 2, 300);
	fill_marker(source, 30);
	vis_frame_push(120, source, 2, 200);
	fill_marker(source, 40);
	vis_frame_push(130, source, 2, 100);

	vis_frame_compute(TRUE, 2, FALSE, 0, pcm, freq);
	g_assert_true(vis_frame_available());
	g_assert_cmpint(pcm[0][0], ==, 40);

	select_marker(115, pcm);
	g_assert_cmpint(pcm[0][0], ==, 20);
	g_assert_cmpint(pcm[1][0], ==, 21);
	select_marker(110, pcm);
	g_assert_cmpint(pcm[0][0], ==, 20);
	select_marker(100, pcm);
	g_assert_cmpint(pcm[0][0], ==, 10);
	vis_frame_selected(pcm, &nch, &length);
	g_assert_cmpint(nch, ==, 2);
	g_assert_cmpint(length, ==, 400);
	g_assert_false(vis_frame_select(99));
	g_assert_false(vis_frame_available());
	vis_frame_compute(TRUE, 2, FALSE, 0, pcm, freq);
	g_assert_cmpint(pcm[0][0], ==, 0);
}

static void test_ring_bounds_and_slow_renderer(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];
	gint i;
	gint last_time = VIS_FRAME_RING_CAPACITY * 10;

	vis_frame_clear();
	for (i = 0; i <= VIS_FRAME_RING_CAPACITY; i++)
	{
		fill_marker(source, (gint16) (i + 1));
		vis_frame_push(i * 10, source, 2, VIS_FRAME_PCM_SAMPLES);
	}
	g_assert_false(vis_frame_select(0));
	g_assert_false(vis_frame_available());
	select_marker(last_time, pcm);
	g_assert_cmpint(pcm[0][0], ==, VIS_FRAME_RING_CAPACITY + 1);
	g_assert_true(vis_frame_select(10));
	g_assert_true(vis_frame_available());
	vis_frame_compute(TRUE, 2, FALSE, 0, pcm, freq);
	g_assert_cmpint(pcm[0][0], ==, 2);
}

static void test_ring_clears_on_seek(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];

	vis_frame_clear();
	fill_marker(source, 5);
	vis_frame_push(100, source, 2, 512);
	fill_marker(source, 6);
	vis_frame_push(110, source, 2, 512);
	select_marker(110, pcm);
	g_assert_cmpint(pcm[0][0], ==, 6);

	vis_frame_clear();
	g_assert_false(vis_frame_available());
	g_assert_false(vis_frame_select(110));
	fill_marker(source, 9);
	vis_frame_push(500, source, 2, 512);
	fill_marker(source, 10);
	vis_frame_push(510, source, 2, 512);
	select_marker(510, pcm);
	g_assert_cmpint(pcm[0][0], ==, 10);
	g_assert_false(vis_frame_select(105));
}

static void test_ring_holds_due_frame_while_paused(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];

	vis_frame_clear();
	fill_marker(source, 3);
	vis_frame_push(200, source, 2, 512);
	fill_marker(source, 4);
	vis_frame_push(210, source, 2, 512);
	select_marker(205, pcm);
	g_assert_cmpint(pcm[0][0], ==, 3);

	fill_marker(source, 7);
	vis_frame_push(220, source, 2, 512);
	select_marker(205, pcm);
	g_assert_cmpint(pcm[0][0], ==, 3);
	select_marker(405, pcm);
	g_assert_cmpint(pcm[0][0], ==, 7);
}

typedef struct
{
	gint time_ms;
	gint16 marker;
	gint iterations;
	gboolean compute;
	gboolean ok;
} SelectThread;

static gpointer select_thread(gpointer data)
{
	SelectThread *thread = data;
	gint i;

	for (i = 0; i < thread->iterations; i++)
	{
		gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
		gint16 freq[2][VIS_FRAME_FREQ_BINS] = {{ 0 }};
		gint nch = 0, length = 0;
		gboolean found;

		if (thread->compute)
			found = vis_frame_select_compute(
				thread->time_ms,
				&(VisFormatRequest){ TRUE, 2, FALSE, 0 },
				pcm, freq, NULL);
		else
			found = vis_frame_select_copy(
				thread->time_ms, pcm, &nch, &length);
		if (!found ||
		    pcm[0][0] != thread->marker ||
		    pcm[1][0] != thread->marker + 1 ||
		    (!thread->compute &&
		     (nch != 2 || length != 400)))
		{
			thread->ok = FALSE;
			return NULL;
		}
	}
	return NULL;
}

static void test_select_copy_uses_caller_buffers(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = -1, length = -1;

	vis_frame_clear();
	fill_marker(source, 10);
	vis_frame_push(100, source, 2, 400);
	fill_marker(source, 20);
	vis_frame_push(200, source, 1, 300);

	g_assert_true(vis_frame_select_copy(150, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 10);
	g_assert_cmpint(pcm[1][0], ==, 11);
	g_assert_cmpint(nch, ==, 2);
	g_assert_cmpint(length, ==, 400);
	g_assert_true(vis_frame_select_copy(200, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 20);
	g_assert_cmpint(nch, ==, 1);
	g_assert_cmpint(length, ==, 300);
	g_assert_false(vis_frame_select_copy(50, pcm, &nch, &length));
	g_assert_cmpint(nch, ==, 0);
	g_assert_cmpint(length, ==, 0);

	g_assert_true(vis_frame_select(100));
	g_assert_true(vis_frame_select_copy(200, pcm, &nch, &length));
	g_assert_true(vis_frame_selected(NULL, &nch, &length));
	g_assert_cmpint(nch, ==, 2);
	g_assert_cmpint(length, ==, 400);
}

static void test_concurrent_selects_are_atomic(void)
{
	enum { THREADS = 4, ITERATIONS = 2000 };
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	SelectThread threads[THREADS];
	GThread *handles[THREADS];
	gint i;

	vis_frame_clear();
	fill_marker(source, 10);
	vis_frame_push(100, source, 2, 400);
	fill_marker(source, 20);
	vis_frame_push(200, source, 2, 400);
	for (i = 0; i < THREADS; i++)
	{
		threads[i] = (SelectThread) {
			.time_ms = (i & 1) ? 200 : 100,
			.marker = (i & 1) ? 20 : 10,
			.iterations = ITERATIONS,
			.compute = i >= 2,
			.ok = TRUE,
		};
		handles[i] = g_thread_new("select", select_thread,
					  &threads[i]);
	}
	for (i = 0; i < THREADS; i++)
	{
		g_thread_join(handles[i]);
		g_assert_true(threads[i].ok);
	}
	vis_frame_clear();
}

static guint transform_count(void)
{
	return vis_trace_count(path, "\"stage\":\"vis.transform\"");
}

static void test_shared_format_cache(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];
	guint before;

	vis_frame_clear();
	fill_sine(source);
	vis_frame_push(100, source, 2, VIS_FRAME_PCM_SAMPLES);
	g_assert_true(vis_frame_select(100));
	before = transform_count();
	vis_frame_compute(FALSE, 0, TRUE, 1, pcm, freq);
	g_assert_cmpuint(transform_count() - before, ==, 1);
	vis_frame_compute(FALSE, 0, TRUE, 1, pcm, freq);
	g_assert_true(vis_frame_select_compute(100,
		&(VisFormatRequest){ FALSE, 0, TRUE, 1 }, pcm, freq, NULL));
	g_assert_cmpuint(transform_count() - before, ==, 1);
	vis_frame_compute(FALSE, 0, TRUE, 2, pcm, freq);
	g_assert_true(vis_frame_select_compute(100,
		&(VisFormatRequest){ FALSE, 0, TRUE, 2 }, pcm, freq, NULL));
	g_assert_cmpuint(transform_count() - before, ==, 3);
	before = vis_trace_count(path, "format=pcm-stereo");
	vis_frame_compute(TRUE, 2, FALSE, 0, pcm, freq);
	g_assert_true(vis_frame_select_compute(100,
		&(VisFormatRequest){ TRUE, 2, FALSE, 0 }, pcm, freq, NULL));
	g_assert_cmpuint(vis_trace_count(path, "format=pcm-stereo") - before,
			 ==, 1);
	fill_stereo(source);
	vis_frame_push(110, source, 2, VIS_FRAME_PCM_SAMPLES);
	g_assert_true(vis_frame_select(110));
	before = transform_count();
	vis_frame_compute(FALSE, 0, TRUE, 1, pcm, freq);
	g_assert_cmpuint(transform_count() - before, ==, 1);
	g_assert_true(vis_frame_select_compute(100,
		&(VisFormatRequest){ FALSE, 0, TRUE, 1 }, pcm, freq, NULL));
	g_assert_cmpuint(transform_count() - before, ==, 1);
}

static void test_prepared_legacy_fetch_and_invalidation(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];
	guint before;

	vis_frame_clear();
	fill_sine(source);
	vis_frame_push(100, source, 2, VIS_FRAME_PCM_SAMPLES);
	g_assert_true(vis_frame_select(100));
	before = transform_count();
	g_assert_false(vis_frame_read_prepared(100,
		&(VisFormatRequest){ FALSE, 0, TRUE, 1 }, pcm, freq));
	g_assert_cmpint(freq[0][0], ==, 0);
	g_assert_cmpuint(transform_count() - before, ==, 0);
	vis_frame_request_formats(&(VisFormatRequest){ FALSE, 0, TRUE, 1 });
	vis_frame_prepare_requested();
	g_assert_cmpuint(transform_count() - before, ==, 1);
	g_assert_true(vis_frame_read_prepared(100,
		&(VisFormatRequest){ FALSE, 0, TRUE, 1 }, pcm, freq));
	g_assert_true(vis_frame_select_compute(100,
		&(VisFormatRequest){ FALSE, 0, TRUE, 1 }, pcm, freq, NULL));
	g_assert_cmpuint(transform_count() - before, ==, 1);
	vis_frame_push(110, source, 2, VIS_FRAME_PCM_SAMPLES);
	g_assert_false(vis_frame_read_prepared(110,
		&(VisFormatRequest){ FALSE, 0, TRUE, 1 }, pcm, freq));
	g_assert_true(vis_frame_select(110));
	vis_frame_prepare_requested();
	g_assert_cmpuint(transform_count() - before, ==, 2);
	g_assert_true(vis_frame_read_prepared(110,
		&(VisFormatRequest){ FALSE, 0, TRUE, 1 }, pcm, freq));
	vis_frame_clear();
	fill_sine(source);
	vis_frame_push(110, source, 2, VIS_FRAME_PCM_SAMPLES);
	g_assert_true(vis_frame_select(110));
	g_assert_false(vis_frame_read_prepared(110,
		&(VisFormatRequest){ FALSE, 0, TRUE, 1 }, pcm, freq));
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
	g_test_add_func("/vis-frame/ring-select-due",
			test_ring_selects_newest_due_frame);
	g_test_add_func("/vis-frame/ring-bounds-slow",
			test_ring_bounds_and_slow_renderer);
	g_test_add_func("/vis-frame/ring-seek-clear",
			test_ring_clears_on_seek);
	g_test_add_func("/vis-frame/ring-pause-hold",
			test_ring_holds_due_frame_while_paused);
	g_test_add_func("/vis-frame/select-copy",
			test_select_copy_uses_caller_buffers);
	g_test_add_func("/vis-frame/select-concurrent",
			test_concurrent_selects_are_atomic);
	g_test_add_func("/vis-frame/shared-format-cache",
			test_shared_format_cache);
	g_test_add_func("/vis-frame/prepared-legacy-fetch",
			test_prepared_legacy_fetch_and_invalidation);
	int result = g_test_run();
	g_unlink(path);
	g_free(path);
	g_rmdir(dir);
	return result;
}
