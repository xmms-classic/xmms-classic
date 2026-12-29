#include <glib.h>
#include <string.h>
#include <unistd.h>

#include "test-vis-server.h"
#include "vis/frame_poll.h"

static gint new_session(void)
{
	return 20000 + (gint) (getpid() % 10000);
}

static void test_poll_carries_declared_wants(void)
{
	TestVisServer server;
	XmmsCtrlVisFrame frame;
	gint session = new_session();
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	gint i;

	test_vis_server_start(&server, session);
	test_vis_server_set_valid(&server, TRUE);
	g_assert_true(vis_frame_poll(session, XMMS_CTRL_VIS_WANT_PCM |
				     XMMS_CTRL_VIS_WANT_FREQ, 2, 1, &frame));
	g_assert_cmpuint(frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	g_assert_cmpuint(frame.wants, ==, XMMS_CTRL_VIS_WANT_PCM |
			 XMMS_CTRL_VIS_WANT_FREQ);
	g_assert_cmpuint(frame.pcm_channels, ==, 2);
	g_assert_cmpuint(frame.freq_channels, ==, 1);
	for (i = 0; i < XMMS_CTRL_VIS_PCM_SAMPLES; i++)
	{
		g_assert_cmpint(frame.pcm[0][i], ==, (gint16) i);
		g_assert_cmpint(frame.pcm[1][i], ==, (gint16) -i);
	}
	for (i = 0; i < XMMS_CTRL_VIS_FREQ_BINS; i++)
		g_assert_cmpint(frame.freq[0][i], ==, (gint16) (i * 3));
	test_vis_server_last_request(&server, &wants, &pcm_channels,
				     &freq_channels);
	g_assert_cmpuint(wants, ==, XMMS_CTRL_VIS_WANT_PCM |
			 XMMS_CTRL_VIS_WANT_FREQ);
	g_assert_cmpuint(pcm_channels, ==, 2);
	g_assert_cmpuint(freq_channels, ==, 1);
	test_vis_server_stop(&server);
}

static void test_empty_frame_is_a_successful_reply(void)
{
	TestVisServer server;
	XmmsCtrlVisFrame frame;
	gint session = new_session();

	test_vis_server_start(&server, session);
	test_vis_server_set_valid(&server, FALSE);
	g_assert_true(vis_frame_poll(session, XMMS_CTRL_VIS_WANT_PCM, 1, 1,
				     &frame));
	g_assert_cmpuint(frame.flags, ==, 0);
	g_assert_cmpuint(frame.wants, ==, XMMS_CTRL_VIS_WANT_PCM);
	g_assert_cmpuint(frame.pcm_channels, ==, 1);
	test_vis_server_stop(&server);
}

static void test_missing_core_fails_the_poll(void)
{
	XmmsCtrlVisFrame frame;

	g_assert_false(vis_frame_poll(new_session(), XMMS_CTRL_VIS_WANT_PCM,
				      1, 1, &frame));
}

static void test_title(void)
{
	TestVisServer server;
	XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_FREQ, 1, 1, 1 };
	XmmsCtrlVisFrame frame;
	gint session = new_session();
	g_autofree gchar *title = NULL;
	g_autofree gchar *stopped = NULL;
	gchar *unchanged = NULL;

	test_vis_server_start(&server, session);
	test_vis_server_set_valid(&server, TRUE);
	g_assert_true(vis_frame_poll_title(session, &request, &frame, &title));
	g_assert_cmpstr(title, ==, "Northern Lights");
	g_assert_cmpuint(frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	g_assert_true(vis_frame_poll_title(session, &request, &frame, &unchanged));
	g_assert_null(unchanged);
	test_vis_server_set_valid(&server, FALSE);
	g_assert_true(vis_frame_poll_title(session, &request, &frame, &stopped));
	g_assert_cmpstr(stopped, ==, "");
	test_vis_server_stop(&server);
}

static void test_legacy_fallback_and_replacement_poll(void)
{
	TestVisServer server;
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;
	XmmsCtrlVisFrame frame;
	gint session = new_session();

	test_vis_server_start(&server, session);
	test_vis_server_set_valid(&server, TRUE);
	subscription = xmms_ctrl_subscription_new(
		session, XMMS_CTRL_SUBSCRIBE_PLAYBACK);
	g_assert_nonnull(subscription);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_LEGACY);
	g_assert_false(xmms_ctrl_subscription_next(subscription, &event, 100));
	xmms_ctrl_subscription_free(subscription);
	g_assert_true(vis_frame_poll(session, XMMS_CTRL_VIS_WANT_PCM, 1, 1,
				     &frame));
	test_vis_server_stop(&server);

	test_vis_server_start(&server, session);
	test_vis_server_set_valid(&server, TRUE);
	g_assert_true(vis_frame_poll(session, XMMS_CTRL_VIS_WANT_FREQ, 1, 1,
				     &frame));
	g_assert_true(vis_frame_poll(session, XMMS_CTRL_VIS_WANT_FREQ, 1, 1,
				     &frame));
	test_vis_server_stop(&server);
}


static gboolean wait_stream_event(VisFrameStream *stream,
				  VisFrameStreamEvent *event,
				  gboolean want_title, guint16 serial_min)
{
	gint64 deadline = g_get_monotonic_time() + 3 * G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		if (vis_frame_stream_next(stream, event, 100) &&
		    event->kind == VIS_FRAME_STREAM_FRAME &&
		    (!want_title || event->has_title))
		{
			if (!want_title || event->serial >= serial_min)
				return TRUE;
		}
		g_usleep(10000);
	}
	return FALSE;
}

static void test_stream_delivery_title_and_old_client(void)
{
	TestVisServer server;
	XmmsCtrlVisRequest request = {
		XMMS_CTRL_VIS_WANT_PCM | XMMS_CTRL_VIS_WANT_FREQ, 2, 1, 1
	};
	VisFrameStream *stream;
	VisFrameStreamEvent event;
	XmmsCtrlVisFrame legacy;
	gint session = new_session();

	test_vis_server_start(&server, session);
	test_vis_server_set_mode(&server, TEST_VIS_SERVER_STREAM);
	test_vis_server_set_valid(&server, TRUE);
	stream = vis_frame_stream_new(session, &request, 20);
	g_assert_nonnull(stream);
	g_assert_true(vis_frame_stream_next(stream, &event, 2000));
	g_assert_cmpint(event.kind, ==, VIS_FRAME_STREAM_FRAME);
	g_assert_cmpuint(event.frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	g_assert_cmpuint(event.frame.wants, ==, request.wants);
	g_assert_cmpuint(event.frame.pcm_channels, ==, 2);
	g_assert_cmpuint(event.frame.freq_channels, ==, 1);
	g_assert_cmpuint(event.generation, ==, 1);
	g_assert_true(event.has_title);
	g_assert_cmpstr(event.title, ==, "Northern Lights");
	g_assert_cmpuint(event.title_revision, ==, 2);
	g_assert_true(wait_stream_event(stream, &event, FALSE, 0));
	g_assert_false(event.has_title);
	g_assert_cmpuint(event.serial, >, 1);
	test_vis_server_set_stream_title(&server, 5, "Jingle Bells");
	g_assert_true(wait_stream_event(stream, &event, TRUE, 0));
	g_assert_cmpstr(event.title, ==, "Jingle Bells");
	g_assert_cmpuint(event.title_revision, ==, 5);
	vis_frame_stream_free(stream);
	g_usleep(50000);
	g_assert_true(vis_frame_poll(session, XMMS_CTRL_VIS_WANT_FREQ, 1, 1,
				     &legacy));
	g_assert_cmpuint(legacy.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	test_vis_server_stop(&server);
}

static void test_stream_legacy_and_unsupported_fallback(void)
{
	TestVisServer server;
	XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_PCM, 1, 1, 0 };
	VisFrameStream *stream;
	VisFrameStreamEvent event;
	gint session = new_session();

	test_vis_server_start(&server, session);
	stream = vis_frame_stream_new(session, &request, 50);
	g_assert_nonnull(stream);
	g_assert_true(vis_frame_stream_next(stream, &event, 2000));
	g_assert_cmpint(event.kind, ==, VIS_FRAME_STREAM_LEGACY);
	g_assert_false(vis_frame_stream_next(stream, &event, 100));
	vis_frame_stream_free(stream);
	test_vis_server_set_mode(&server, TEST_VIS_SERVER_V2);
	stream = vis_frame_stream_new(session, &request, 50);
	g_assert_nonnull(stream);
	g_assert_true(vis_frame_stream_next(stream, &event, 2000));
	g_assert_cmpint(event.kind, ==, VIS_FRAME_STREAM_UNSUPPORTED);
	vis_frame_stream_free(stream);
	test_vis_server_stop(&server);
}

static void test_stream_stale_and_reconnect(void)
{
	TestVisServer server;
	XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_FREQ, 1, 1, 1 };
	VisFrameStream *stream;
	VisFrameStreamEvent event;
	gint session = new_session();

	test_vis_server_start(&server, session);
	test_vis_server_set_mode(&server, TEST_VIS_SERVER_STREAM);
	test_vis_server_set_valid(&server, TRUE);
	test_vis_server_set_stream_clock(&server, TRUE, 10, 500);
	stream = vis_frame_stream_new(session, &request, 20);
	g_assert_nonnull(stream);
	g_assert_true(vis_frame_stream_next(stream, &event, 2000));
	g_assert_cmpuint(event.serial, ==, 10);
	g_assert_cmpuint(event.time_ms, ==, 500);
	test_vis_server_set_stream_clock(&server, TRUE, 10, 400);
	g_assert_false(vis_frame_stream_next(stream, &event, 200));
	test_vis_server_set_stream_clock(&server, TRUE, 9, 600);
	g_assert_false(vis_frame_stream_next(stream, &event, 200));
	test_vis_server_set_stream_clock(&server, TRUE, 11, 700);
	g_assert_true(vis_frame_stream_next(stream, &event, 2000));
	g_assert_cmpuint(event.serial, ==, 11);
	g_assert_cmpuint(event.time_ms, ==, 700);
	test_vis_server_drop_stream(&server);
	{
		gint64 deadline = g_get_monotonic_time() + 3 * G_TIME_SPAN_SECOND;
		gboolean reconnected = FALSE;

		while (g_get_monotonic_time() < deadline)
		{
			if (vis_frame_stream_next(stream, &event, 100) &&
			    event.kind == VIS_FRAME_STREAM_FRAME &&
			    event.reconnected)
			{
				reconnected = TRUE;
				break;
			}
			g_usleep(10000);
		}
		g_assert_true(reconnected);
	}
	g_assert_false(event.replaced);
	g_assert_cmpuint(event.generation, ==, 1);
	test_vis_server_stop(&server);
	test_vis_server_start(&server, session);
	test_vis_server_set_mode(&server, TEST_VIS_SERVER_STREAM);
	test_vis_server_set_valid(&server, TRUE);
	{
		gint64 deadline = g_get_monotonic_time() + 3 * G_TIME_SPAN_SECOND;
		gboolean replaced = FALSE;

		while (g_get_monotonic_time() < deadline)
		{
			if (vis_frame_stream_next(stream, &event, 100) &&
			    event.kind == VIS_FRAME_STREAM_FRAME &&
			    event.replaced)
			{
				replaced = TRUE;
				break;
			}
			g_usleep(10000);
		}
		g_assert_true(replaced);
	}
	g_assert_true(event.reconnected);
	g_assert_cmpuint(event.generation, ==, 2);
	g_assert_cmpuint(event.serial, ==, 1);
	g_assert_cmpuint(event.time_ms, ==, 100);
	vis_frame_stream_free(stream);
	test_vis_server_stop(&server);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/visclient/title", test_title);
	g_test_add_func("/visclient/poll-wants",
			test_poll_carries_declared_wants);
	g_test_add_func("/visclient/empty-frame",
			test_empty_frame_is_a_successful_reply);
	g_test_add_func("/visclient/core-gone", test_missing_core_fails_the_poll);
	g_test_add_func("/visclient/legacy-fallback-replacement-poll",
			test_legacy_fallback_and_replacement_poll);
	g_test_add_func("/visclient/stream-delivery-title-legacy",
			test_stream_delivery_title_and_old_client);
	g_test_add_func("/visclient/stream-legacy-unsupported",
			test_stream_legacy_and_unsupported_fallback);
	g_test_add_func("/visclient/stream-stale-reconnect",
			test_stream_stale_and_reconnect);
	return g_test_run();
}
