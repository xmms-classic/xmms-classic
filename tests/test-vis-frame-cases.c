#include <glib.h>
#include <string.h>
#include "../xmms/vis_frame.h"

static void fill_capture_marker(gint16 data[2][VIS_FRAME_PCM_SAMPLES],
				gint16 value)
{
	gint i;

	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		data[0][i] = value;
		data[1][i] = (gint16) (value + 1);
	}
}

static void test_capture_consumer_predicate(void)
{
	VisFormatRequest formats = { FALSE, 0, TRUE, 1 };

	vis_frame_reset_capture_state();
	g_assert_false(vis_frame_capture_active());
	vis_frame_set_inprocess_consumer(TRUE);
	g_assert_true(vis_frame_capture_active());
	vis_frame_set_inprocess_consumer(FALSE);
	g_assert_false(vis_frame_capture_active());
	vis_frame_set_stream_clients(1);
	g_assert_true(vis_frame_capture_active());
	vis_frame_set_stream_clients(0);
	g_assert_false(vis_frame_capture_active());
	vis_frame_request_formats(&formats);
	g_assert_true(vis_frame_capture_active());
	vis_frame_reset_capture_state();
	g_assert_false(vis_frame_capture_active());
}

static void test_interleaved_push_and_tail(void)
{
	gint16 interleaved[2 * VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0, length = 0;
	gint i;

	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		interleaved[i * 2] = (gint16) (i * 2);
		interleaved[i * 2 + 1] = (gint16) (i * 2 + 100);
	}
	vis_frame_clear();
	vis_frame_push_interleaved(300, interleaved, 2,
				   VIS_FRAME_PCM_SAMPLES);
	g_assert_true(vis_frame_select_copy(300, pcm, &nch, &length));
	g_assert_cmpint(nch, ==, 2);
	g_assert_cmpint(length, ==, VIS_FRAME_PCM_SAMPLES);
	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		g_assert_cmpint(pcm[0][i], ==, interleaved[i * 2]);
		g_assert_cmpint(pcm[1][i], ==, interleaved[i * 2 + 1]);
	}
	vis_frame_clear();
	for (i = 0; i < 3; i++)
	{
		interleaved[i * 2] = (gint16) (i + 10);
		interleaved[i * 2 + 1] = (gint16) (-i - 10);
	}
	vis_frame_push_interleaved(310, interleaved, 2, 3);
	g_assert_true(vis_frame_select_copy(310, pcm, &nch, &length));
	g_assert_cmpint(nch, ==, 2);
	g_assert_cmpint(length, ==, 3);
	g_assert_cmpint(pcm[0][0], ==, 10);
	g_assert_cmpint(pcm[1][2], ==, -12);
	g_assert_cmpint(pcm[0][3], ==, 0);
	g_assert_cmpint(pcm[1][3], ==, 0);
	g_assert_cmpint(pcm[0][VIS_FRAME_PCM_SAMPLES - 1], ==, 0);
	vis_frame_clear();
	interleaved[0] = 7;
	interleaved[1] = 8;
	interleaved[2] = 9;
	vis_frame_push_interleaved(320, interleaved, 1, 3);
	g_assert_true(vis_frame_select_copy(320, pcm, &nch, &length));
	g_assert_cmpint(nch, ==, 1);
	g_assert_cmpint(pcm[0][0], ==, 7);
	g_assert_cmpint(pcm[0][1], ==, 8);
	g_assert_cmpint(pcm[0][2], ==, 9);
	g_assert_cmpint(pcm[0][3], ==, 0);
	for (i = 3; i < VIS_FRAME_PCM_SAMPLES; i++)
		g_assert_cmpint(pcm[0][i], ==, 0);
	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
		g_assert_cmpint(pcm[1][i], ==, 0);
}

static void test_ring_direct_selection_edges(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0, length = 0;

	vis_frame_clear();
	fill_capture_marker(source, 10);
	vis_frame_push(100, source, 2, 400);
	fill_capture_marker(source, 20);
	vis_frame_push(100, source, 2, 400);
	g_assert_true(vis_frame_select_copy(100, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 20);
	fill_capture_marker(source, 30);
	vis_frame_push(90, source, 2, 400);
	g_assert_true(vis_frame_select_copy(100, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 20);
	g_assert_true(vis_frame_select_copy(90, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 30);
}

static void test_ring_disordered_selection_is_bounded(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0, length = 0;
	gint i;

	vis_frame_clear();
	for (i = 0; i < VIS_FRAME_RING_CAPACITY; i++)
	{
		fill_capture_marker(source, (gint16) (i + 1));
		vis_frame_push(i * 10, source, 2, 400);
	}
	fill_capture_marker(source, 5000);
	vis_frame_push(5, source, 2, 400);
	fill_capture_marker(source, 5001);
	vis_frame_push(5, source, 2, 400);
	fill_capture_marker(source, 5002);
	vis_frame_push(20500, source, 2, 400);

	vis_frame_select_work = 0;
	g_assert_true(vis_frame_select_copy(20500, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 5002);
	g_assert_cmpuint(vis_frame_select_work, >, 0);
	g_assert_cmpuint(vis_frame_select_work, <=, 16);

	vis_frame_select_work = 0;
	g_assert_true(vis_frame_select_copy(20469, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 2047);
	g_assert_cmpuint(vis_frame_select_work, <=, 16);

	vis_frame_select_work = 0;
	g_assert_true(vis_frame_select_copy(6, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 5001);
	g_assert_cmpuint(vis_frame_select_work, <=, 16);

	vis_frame_select_work = 0;
	g_assert_false(vis_frame_select_copy(4, pcm, &nch, &length));
	g_assert_cmpuint(vis_frame_select_work, <=, 16);

	vis_frame_select_work = 0;
	g_assert_true(vis_frame_select_copy(5000, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 501);
	g_assert_cmpuint(vis_frame_select_work, <=, 16);
	vis_frame_clear();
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

void register_vis_frame_capture_tests(void)
{
	g_test_add_func("/vis-frame/title-revision", test_title_revision);
	g_test_add_func("/vis-frame/capture-consumer",
			test_capture_consumer_predicate);
	g_test_add_func("/vis-frame/interleaved-push",
			test_interleaved_push_and_tail);
	g_test_add_func("/vis-frame/ring-direct-edges",
			test_ring_direct_selection_edges);
	g_test_add_func("/vis-frame/ring-disordered-bounded",
			test_ring_disordered_selection_is_bounded);
}
