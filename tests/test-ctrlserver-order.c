#include <errno.h>
#include "test-ctrlserver-support.h"
#include "test-ctrlserver-reactor.h"
#include "test-ctrlserver-dispatch.h"

static guint outbox_pending_count(CtrlDispatchHarness *harness)
{
	return xmms_ctrl_outbox_pending_count(
		xmms_ctrl_reactor_outbox(harness->reactor));
}

static gboolean wait_outbox_pending(XmmsCtrlOutbox *outbox, gboolean pending,
				    gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	for (;;)
	{
		gboolean now = xmms_ctrl_outbox_pending_count(outbox) > 0;

		if (now == pending)
			return TRUE;
		if (g_get_monotonic_time() >= deadline)
			return FALSE;
		g_usleep(10000);
	}
}

static void assert_no_bytes(gint fd)
{
	gchar byte;
	gssize got = recv(fd, &byte, 1, MSG_DONTWAIT);

	g_assert_cmpint(got, ==, -1);
	g_assert_cmpint(errno, ==, EAGAIN);
}

static void add_slow_plugin(FakeBackend *fake, guint16 index, gsize length)
{
	gchar *description = g_malloc0(length + 1);

	memset(description, 'a' + (index % 26), length);
	g_ptr_array_add(fake->plugins,
			xmms_ctrl_plugin_info_new(index, XMMS_CTRL_PLUGIN_VIS,
						  0, "slow.so", description));
	g_free(description);
}

/* The enqueue acknowledgement reaches the client before the owner action. */
static void test_enqueue_ack_order(void)
{
	CtrlDispatchHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fd;

	ctrl_dispatch_harness_start(&harness);
	fd = ctrl_test_connect(&harness.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_PLAY, NULL, 0);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	g_assert_cmpuint(ctrl_dispatch_harness_drains(&harness), ==, 0);
	g_assert_cmpuint(ctrl_dispatch_harness_actions(&harness), ==, 0);
	ctrl_dispatch_harness_drain(&harness);
	g_assert_true(ctrl_dispatch_harness_wait_drained(&harness, 1, 2000));
	g_assert_cmpuint(ctrl_dispatch_harness_actions(&harness), ==, 1);
	g_assert_cmpuint(ctrl_dispatch_harness_last_command(&harness), ==,
			 CMD_PLAY);
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	ctrl_dispatch_harness_stop(&harness);
}

/* The client sees one acknowledgement, then the peer closes. */
static void test_no_duplicate_ack(void)
{
	CtrlDispatchHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fd;

	ctrl_dispatch_harness_start(&harness);
	ctrl_dispatch_harness_freeze_after(&harness, 1);
	fd = ctrl_test_connect(&harness.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_PLAY, NULL, 0);
	g_assert_true(ctrl_dispatch_harness_wait_served(&harness, 1, 2000));
	ctrl_dispatch_harness_drain(&harness);
	g_assert_true(ctrl_dispatch_harness_wait_drained(&harness, 1, 2000));
	ctrl_dispatch_harness_unfreeze(&harness);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	ctrl_dispatch_harness_stop(&harness);
}

/* The completion acknowledgement waits for the owner action. */
static void test_playlist_completion_ack_order(void)
{
	const gchar playlist[] = "track.mp3";
	CtrlDispatchHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fd;

	ctrl_dispatch_harness_start(&harness);
	/* The owner has taken over dispatch, so playlist work queues. */
	ctrl_dispatch_harness_drain(&harness);
	g_assert_true(ctrl_dispatch_harness_wait_drained(&harness, 1, 2000));
	ctrl_dispatch_harness_freeze_after(&harness, 1);
	ctrl_dispatch_harness_block(&harness, TRUE);
	fd = ctrl_test_connect(&harness.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_PLAYLIST_ADD_URL_STRING, playlist,
		     sizeof (playlist));
	g_assert_true(ctrl_dispatch_harness_wait_served(&harness, 1, 2000));
	g_assert_cmpuint(outbox_pending_count(&harness), ==, 0);
	g_assert_cmpuint(ctrl_dispatch_harness_actions(&harness), ==, 0);
	ctrl_dispatch_harness_drain(&harness);
	g_assert_true(ctrl_dispatch_harness_wait_entered(&harness, 2000));
	/* The completion acknowledgement waits for the action. */
	assert_no_bytes(fd);
	g_assert_cmpuint(ctrl_dispatch_harness_actions(&harness), ==, 0);
	ctrl_dispatch_harness_block(&harness, FALSE);
	g_assert_true(ctrl_dispatch_harness_wait_drained(&harness, 2, 2000));
	g_assert_cmpuint(ctrl_dispatch_harness_actions(&harness), ==, 1);
	g_assert_cmpuint(ctrl_dispatch_harness_last_command(&harness), ==,
			 CMD_PLAYLIST_ADD_URL_STRING);
	g_assert_cmpstr(ctrl_dispatch_harness_last_payload(&harness), ==,
			 playlist);
	ctrl_dispatch_harness_unfreeze(&harness);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	ctrl_dispatch_harness_stop(&harness);
}

/* Playlist edits wait for the owner, then acknowledge after it runs. */
static void test_playlist_before_drain_completion(void)
{
	const gchar playlist[] = "queued.mp3";
	CtrlDispatchHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fd;

	ctrl_dispatch_harness_start(&harness);
	fd = ctrl_test_connect(&harness.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_PLAYLIST_ADD_URL_STRING, playlist,
		     sizeof (playlist));
	g_assert_true(ctrl_dispatch_harness_wait_served(&harness, 1, 2000));
	assert_no_bytes(fd);
	g_assert_cmpuint(ctrl_dispatch_harness_actions(&harness), ==, 0);
	ctrl_dispatch_harness_drain(&harness);
	g_assert_true(ctrl_dispatch_harness_wait_drained(&harness, 1, 2000));
	g_assert_cmpuint(ctrl_dispatch_harness_actions(&harness), ==, 1);
	g_assert_false(ctrl_dispatch_harness_action_on_reader(&harness));
	g_assert_cmpuint(ctrl_dispatch_harness_last_command(&harness), ==,
			 CMD_PLAYLIST_ADD_URL_STRING);
	g_assert_cmpstr(ctrl_dispatch_harness_last_payload(&harness), ==,
			 playlist);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	ctrl_dispatch_harness_stop(&harness);
}

/* One reply from the owner, with no trailing acknowledgement. */
static void test_extended_single_reply(void)
{
	const gchar request[] = "xmms\0output_plugin";
	CtrlDispatchHarness harness;
	XmmsCtrlConfigReply config;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gchar byte;
	gssize got;
	gint fd;

	ctrl_dispatch_harness_start(&harness);
	harness.fake.stored_value = g_strdup("libALSA.so");
	ctrl_dispatch_harness_freeze_after(&harness, 1);
	fd = ctrl_test_connect(&harness.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_CONFIG_GET, request, sizeof (request));
	g_assert_true(ctrl_dispatch_harness_wait_served(&harness, 1, 2000));
	got = recv(fd, &byte, 1, MSG_DONTWAIT);
	g_assert_cmpint(got, ==, -1);
	g_assert_cmpint(errno, ==, EAGAIN);
	g_assert_cmpuint(outbox_pending_count(&harness), ==, 0);
	ctrl_dispatch_harness_drain(&harness);
	g_assert_true(ctrl_dispatch_harness_wait_drained(&harness, 1, 2000));
	ctrl_dispatch_harness_unfreeze(&harness);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==,
			 sizeof (config) + strlen("libALSA.so") + 1);
	memcpy(&config, reply, sizeof (config));
	g_assert_cmpuint(config.found, ==, 1);
	g_assert_cmpstr((gchar *) reply + sizeof (config), ==, "libALSA.so");
	g_free(reply);
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	g_free(harness.fake.stored_value);
	ctrl_dispatch_harness_stop(&harness);
}

/* A slow peer's pending reply does not delay another client's ACK. */
static void test_slow_peer_enqueue_ack(void)
{
	XmmsCtrlCategoryRequest request = { XMMS_CTRL_PLUGIN_VIS, 0 };
	CtrlDispatchHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	XmmsCtrlOutbox *outbox;
	gint slow_fd;
	gint fd;
	guint i;

	ctrl_dispatch_harness_start(&harness);
	harness.slow_sndbuf = 4096;
	harness.fake.plugins =
		g_ptr_array_new_with_free_func(xmms_ctrl_plugin_info_free);
	for (i = 0; i < 8; i++)
		add_slow_plugin(&harness.fake, (guint16) i, 8000);
	outbox = xmms_ctrl_reactor_outbox(harness.reactor);

	slow_fd = ctrl_test_connect(&harness.address);
	send_request(slow_fd, CMD_PLUGIN_LIST, &request, sizeof (request));
	g_assert_true(ctrl_dispatch_harness_wait_served(&harness, 1, 2000));
	ctrl_dispatch_harness_drain(&harness);
	g_assert_true(ctrl_dispatch_harness_wait_drained(&harness, 1, 2000));
	g_assert_true(wait_outbox_pending(outbox, TRUE, 2000));
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), >, 0);

	fd = ctrl_test_connect(&harness.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_PLAY, NULL, 0);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), >, 0);
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	close(slow_fd);
	ctrl_dispatch_harness_stop(&harness);
	g_ptr_array_unref(harness.fake.plugins);
}

static void test_v1_rejects_v2_only_commands(void)
{
	const guint16 commands[] = {
		CMD_SYNC, CMD_SUBSCRIBE, CMD_UNSUBSCRIBE,
		CMD_PLAYBACK_SNAPSHOT, CMD_PLAYBACK_STATE,
		CMD_PLAYBACK_POSITION, CMD_SHUTDOWN_EVENT
	};
	CtrlDispatchHarness harness;
	guint i;

	ctrl_dispatch_harness_start(&harness);
	for (i = 0; i < G_N_ELEMENTS(commands); i++)
	{
		gint fd = ctrl_test_connect(&harness.address);

		ctrl_test_set_recv_timeout(fd, 2000);
		send_request(fd, commands[i], NULL, 0);
		g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
		close(fd);
	}
	g_assert_cmpuint(ctrl_dispatch_harness_actions(&harness), ==, 0);
	g_assert_cmpuint(outbox_pending_count(&harness), ==, 0);
	ctrl_dispatch_harness_stop(&harness);
}

void register_ctrlserver_order_tests(void)
{
	g_test_add_func("/ctrlserver/v1-rejects-v2-only-commands",
			test_v1_rejects_v2_only_commands);
	g_test_add_func("/ctrlserver/enqueue-ack-order",
			test_enqueue_ack_order);
	g_test_add_func("/ctrlserver/no-duplicate-ack",
			test_no_duplicate_ack);
	g_test_add_func("/ctrlserver/playlist-completion-ack-order",
			test_playlist_completion_ack_order);
	g_test_add_func("/ctrlserver/playlist-before-drain-completion",
			test_playlist_before_drain_completion);
	g_test_add_func("/ctrlserver/extended-single-reply",
			test_extended_single_reply);
	g_test_add_func("/ctrlserver/slow-peer-enqueue-ack",
			test_slow_peer_enqueue_ack);
}
