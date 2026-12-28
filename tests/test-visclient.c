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
	return g_test_run();
}
