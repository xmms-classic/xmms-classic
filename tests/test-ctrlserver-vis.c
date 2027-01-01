#include "vis-trace-check.h"
#include <string.h>
#include "test-ctrlserver-support.h"
#include "../xmms/vis_frame.h"
#include "../xmms/vis_frame_request.h"
#include "test-ctrlserver-vis-stream.h"

static gchar *path;
static gint legacy_time = 100;

static guint transform_count(void)
{
	return vis_trace_count(path, "\"stage\":\"vis.transform\"");
}

static gboolean cached_vis_frame(gpointer data,
				 const XmmsCtrlVisRequest *request,
				 XmmsCtrlVisFrame *frame)
{
	(void) data;
	return vis_frame_serve_request(legacy_time, request, frame);
}

static void fill_vis_source(gint16 source[2][VIS_FRAME_PCM_SAMPLES])
{
	gint i;

	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		source[0][i] = (i & 1) ? 12000 : -12000;
		source[1][i] = (i & 1) ? -12000 : 12000;
	}
}

static void request_vis_frame(const XmmsCtrlBackend *backend,
			      const XmmsCtrlVisRequest *request,
			      XmmsCtrlVisFrame *frame)
{
	struct timeval timeout = { 0, 500000 };
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];
	gint configured;

	open_pair(sv);
	configured = setsockopt(sv[0], SOL_SOCKET, SO_RCVTIMEO, &timeout,
				sizeof (timeout));
	g_assert_cmpint(configured, ==, 0);
	send_request(sv[0], CMD_VIS_FRAME, request, sizeof (*request));
	g_assert_cmpint(xmms_ctrl_serve_one(backend, NULL, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (*frame));
	memcpy(frame, reply, sizeof (*frame));
	g_free(reply);
	close_pair(sv);
}

static void test_prepared_legacy_frame_and_socket_progress(void)
{
	XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_FREQ, 1, 1, 0 };
	XmmsCtrlVisFrame frame;
	XmmsCtrlVisFrame reference;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend = fake_backend(&fake);
	VisFormatRequest formats = { FALSE, 0, TRUE, 1 };
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	guint before;

	backend.vis_frame = cached_vis_frame;
	vis_frame_clear();
	fill_vis_source(source);
	vis_frame_push(100, source, 2, VIS_FRAME_PCM_SAMPLES);
	legacy_time = 100;
	before = transform_count();
	request_vis_frame(&backend, &request, &frame);
	g_assert_cmpuint(frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	g_assert_cmpuint(frame.wants, ==, request.wants);
	g_assert_cmpuint(frame.pcm_channels, ==, 0);
	g_assert_cmpuint(frame.freq_channels, ==, 1);
	g_assert_cmpuint(transform_count() - before, ==, 1);
	request_vis_frame(&backend, &request, &frame);
	g_assert_cmpuint(frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	g_assert_cmpuint(transform_count() - before, ==, 1);
	vis_frame_request_formats(&formats);
	g_assert_true(vis_frame_select(100));
	vis_frame_prepare_requested();
	g_assert_cmpuint(transform_count() - before, ==, 1);
	g_assert_true(vis_frame_select_compute(100, &formats,
					       reference.pcm, reference.freq,
					       NULL));
	g_assert_cmpmem(frame.freq, sizeof (frame.freq),
			reference.freq, sizeof (reference.freq));

	legacy_time = 110;
	vis_frame_push(110, source, 2, VIS_FRAME_PCM_SAMPLES);
	request_vis_frame(&backend, &request, &frame);
	g_assert_cmpuint(frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	g_assert_cmpuint(transform_count() - before, ==, 2);
	vis_frame_request_formats(&formats);
	g_assert_true(vis_frame_select(110));
	vis_frame_prepare_requested();
	g_assert_cmpuint(transform_count() - before, ==, 2);
	vis_frame_clear();
}

static void test_serve_audible_serial_race(void)
{
	XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_FREQ, 1, 1, 0 };
	XmmsCtrlVisFrame frame;
	VisFormatRequest formats = { FALSE, 0, TRUE, 1 };
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	guint64 previous = 0;
	double next_push = -40.0, next_idle = 0;
	gint next_poll = 0;
	guint pushes = 0, served = 0, invalid = 0;

	vis_frame_clear();
	vis_frame_request_formats(&formats);
	for (gint now = 0; now < 10000; now++)
	{
		while (next_push <= now)
		{
			fill_vis_source(source);
			source[0][0] = (gint16) pushes;
			vis_frame_push((gint) next_push + 40, source, 2,
				       VIS_FRAME_PCM_SAMPLES);
			pushes++;
			next_push += 512000.0 / 44100.0;
		}
		if (now >= next_idle)
		{
			if (vis_frame_select(now))
				vis_frame_prepare_requested();
			next_idle += 10.0;
		}
		if (now == next_poll)
		{
			guint64 serial = 0;

			served++;
			if (!vis_frame_serve_request_serial(now, &request,
							    &frame, &serial) ||
			    !(frame.flags & XMMS_CTRL_VIS_FRAME_VALID) ||
			    !serial)
				invalid++;
			else
			{
				g_assert_cmpuint(serial, >=, previous);
				previous = serial;
			}
			next_poll += 16;
		}
	}
	g_test_message("served=%u invalid=%u", served, invalid);
	g_assert_cmpuint(invalid, ==, 0);
	g_assert_cmpuint(served, >=, 600);
	vis_frame_clear();
}

static gint64 fake_request_now;

static gint64 read_fake_request_clock(void)
{
	return fake_request_now;
}

static void test_legacy_poll_renews_capture_demand(void)
{
	XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_FREQ, 1, 1, 0 };
	XmmsCtrlVisFrame frame;
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint64 start;

	vis_frame_reset_capture_state();
	vis_frame_clear();
	start = 1000 * G_USEC_PER_SEC;
	fake_request_now = start;
	vis_frame_set_request_clock(read_fake_request_clock);
	fill_vis_source(source);
	vis_frame_push(100, source, 2, VIS_FRAME_PCM_SAMPLES);
	g_assert_false(vis_frame_capture_active());
	g_assert_true(vis_frame_serve_request(100, &request, &frame));
	g_assert_true(vis_frame_capture_active());

	fake_request_now = start + G_USEC_PER_SEC * 3 / 2;
	g_assert_true(vis_frame_capture_active());
	g_assert_true(vis_frame_serve_request(100, &request, &frame));
	fake_request_now = start + G_USEC_PER_SEC * 5 / 2;
	g_assert_true(vis_frame_capture_active());
	fake_request_now = start + G_USEC_PER_SEC * 7 / 2;
	g_assert_true(vis_frame_capture_active());
	fake_request_now++;
	g_assert_false(vis_frame_capture_active());
	g_assert_true(vis_frame_serve_request(100, &request, &frame));
	g_assert_true(vis_frame_capture_active());

	vis_frame_set_request_clock(NULL);
	vis_frame_reset_capture_state();
	vis_frame_clear();
}

static void test_ring_order_restores_sorted_selection(void)
{
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0, length = 0;
	gint next_time = 200;
	guint unsorted_before, sorted_before;
	gint i;

	vis_frame_clear();
	fill_vis_source(source);
	unsorted_before = vis_trace_count(path, "\"stage\":\"vis.ring-order\",\"detail\":\"sorted=0\"");
	sorted_before = vis_trace_count(path, "\"stage\":\"vis.ring-order\",\"detail\":\"sorted=1\"");
	for (i = 0; i < 3; i++)
	{
		source[0][0] = (gint16) (10 + i * 10);
		vis_frame_push(100 + i * 10, source, 2, 400);
	}
	g_assert_cmpuint(vis_trace_count(path,
		"\"stage\":\"vis.ring-order\",\"detail\":\"sorted=0\""),
		==, unsorted_before);
	source[0][0] = 5;
	vis_frame_push(90, source, 2, 400);
	g_assert_cmpuint(vis_trace_count(path,
		"\"stage\":\"vis.ring-order\",\"detail\":\"sorted=0\""),
		==, unsorted_before + 1);
	g_assert_true(vis_frame_select_copy(120, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 30);
	g_assert_true(vis_frame_select_copy(90, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, 5);

	for (i = 0; i < VIS_FRAME_RING_CAPACITY; i++)
	{
		source[0][0] = (gint16) (i + 1);
		vis_frame_push(next_time + i * 10, source, 2, 400);
	}
	g_assert_cmpuint(vis_trace_count(path,
		"\"stage\":\"vis.ring-order\",\"detail\":\"sorted=0\""),
		==, unsorted_before + 1);
	g_assert_cmpuint(vis_trace_count(path,
		"\"stage\":\"vis.ring-order\",\"detail\":\"sorted=1\""),
		==, sorted_before + 1);
	g_assert_true(vis_frame_select_copy(next_time +
		(VIS_FRAME_RING_CAPACITY - 1) * 10, pcm, &nch, &length));
	g_assert_cmpint(pcm[0][0], ==, VIS_FRAME_RING_CAPACITY);
	vis_frame_clear();
}

static void test_vis_frame_mirrors_wants(void)
{
	XmmsCtrlVisRequest request = {
		XMMS_CTRL_VIS_WANT_PCM | XMMS_CTRL_VIS_WANT_FREQ, 2, 1, 0
	};
	XmmsCtrlVisFrame frame;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint i;
	int sv[2];

	fake.vis_valid = TRUE;
	fake.vis_frame.wants = request.wants;
	fake.vis_frame.pcm_channels = 2;
	fake.vis_frame.freq_channels = 1;
	fake.vis_frame.flags = XMMS_CTRL_VIS_FRAME_VALID;
	for (i = 0; i < XMMS_CTRL_VIS_PCM_SAMPLES; i++)
	{
		fake.vis_frame.pcm[0][i] = (gint16) i;
		fake.vis_frame.pcm[1][i] = (gint16) -i;
	}
	for (i = 0; i < XMMS_CTRL_VIS_FREQ_BINS; i++)
		fake.vis_frame.freq[0][i] = (gint16) (i * 3);

	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_VIS_FRAME, &request, sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	g_assert_cmpuint(fake.vis_request.wants, ==, request.wants);
	g_assert_cmpuint(fake.vis_request.pcm_channels, ==, 2);
	g_assert_cmpuint(fake.vis_request.freq_channels, ==, 1);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (frame));
	memcpy(&frame, reply, sizeof (frame));
	g_assert_cmpuint(frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	g_assert_cmpuint(frame.wants, ==, request.wants);
	g_assert_cmpuint(frame.pcm_channels, ==, 2);
	g_assert_cmpuint(frame.freq_channels, ==, 1);
	g_assert_cmpmem(frame.pcm, sizeof (fake.vis_frame.pcm),
			fake.vis_frame.pcm, sizeof (fake.vis_frame.pcm));
	g_assert_cmpmem(frame.freq, sizeof (fake.vis_frame.freq),
			fake.vis_frame.freq, sizeof (fake.vis_frame.freq));

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
}

static void test_vis_empty_frame_is_defined(void)
{
	XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_PCM, 1, 0, 0 };
	XmmsCtrlVisFrame frame;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];

	fake.vis_valid = FALSE;
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_VIS_FRAME, &request, sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	g_assert_cmpuint(hdr.data_length, ==, sizeof (frame));
	memcpy(&frame, reply, sizeof (frame));
	g_assert_cmpuint(frame.flags, ==, 0);
	g_assert_cmpuint(frame.wants, ==, request.wants);
	g_assert_cmpuint(frame.pcm_channels, ==, 1);

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
}

static guint16 read_title(guint16 revision, gchar *dest, gsize size)
{
	if (revision != 7)
		g_strlcpy(dest, "Deck the Halls", size);
	return 7;
}

static void test_title_only_on_change(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend = fake_backend(&fake);
	const guint16 revisions[] = { 0, 1, 7 };

	backend.vis_title = read_title;
	for (guint i = 0; i < G_N_ELEMENTS(revisions); i++)
	{
		XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_FREQ, 1, 1, revisions[i] };
		ServerPktHeader hdr;
		gpointer reply = NULL;
		int sv[2];

		open_pair(sv);
		send_request(sv[0], CMD_VIS_FRAME, &request, sizeof (request));
		g_assert_cmpint(xmms_ctrl_serve_one(&backend, NULL, sv[1]), ==,
				XMMS_CTRL_SERVE_CLOSE);
		recv_reply(sv[0], &hdr, &reply);
		if (request.title_revision == 1)
		{
			XmmsCtrlVisTitleFrame *update = reply;

			g_assert_cmpuint(hdr.data_length, ==, sizeof (*update));
			g_assert_cmpuint(update->title_revision, ==, 7);
			g_assert_cmpstr(update->title, ==, "Deck the Halls");
		}
		else
			g_assert_cmpuint(hdr.data_length, ==, sizeof (XmmsCtrlVisFrame));
		g_free(reply);
		close_pair(sv);
	}
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_autofree gchar *dir = g_dir_make_tmp("vis-trace-XXXXXX", NULL);
	g_assert_nonnull(dir);
	path = vis_trace_setup(dir, TRUE);
	g_test_add_func("/ctrlserver/vis-title", test_title_only_on_change);
	g_test_add_func("/ctrlserver/vis-frame",
			test_vis_frame_mirrors_wants);
	g_test_add_func("/ctrlserver/vis-empty-frame",
			test_vis_empty_frame_is_defined);
	g_test_add_func("/ctrlserver/vis-prepared-cache",
			test_prepared_legacy_frame_and_socket_progress);
	g_test_add_func("/ctrlserver/vis-poll-renews-capture",
			test_legacy_poll_renews_capture_demand);
	g_test_add_func("/ctrlserver/vis-ring-order-restored",
			test_ring_order_restores_sorted_selection);
	g_test_add_func("/ctrlserver/vis-audible-serial-race",
			test_serve_audible_serial_race);
	g_test_add_func("/ctrlserver/vis-stream-wire",
			test_vis_stream_wire_layout);
	g_test_add_func("/ctrlserver/vis-stream-title-stale",
			test_vis_stream_hub_title_and_stale);
	g_test_add_func("/ctrlserver/vis-stream-dedup-idle",
			test_vis_stream_hub_dedup_and_idle);
	g_test_add_func("/ctrlserver/vis-stream-stalled-control",
			test_vis_stream_hub_stalled_and_control);
	int result = g_test_run();
	g_unlink(path);
	g_free(path);
	g_rmdir(dir);
	return result;
}
