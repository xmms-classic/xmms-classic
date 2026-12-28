#include "test-ctrlserver-wake.h"

static gint connect_v2(WakeHarness *harness)
{
	XmmsCtrlV2HelloReply hello = { 0 };
	gint fd = wake_connect(harness);

	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &hello, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	return fd;
}

static void expect_int_reply(XmmsCtrlV2Client *client, guint32 id,
			     guint32 command, gint expected)
{
	XmmsCtrlV2Reply reply = { { 0 }, NULL };

	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id, command, &reply, 1000), ==,
		XMMS_CTRL_V2_OUTCOME_OK);
	g_assert_nonnull(reply.data);
	g_assert_cmpint(*(gint *) reply.data, ==, expected);
	g_free(reply.data);
}

static void expect_empty_reply(XmmsCtrlV2Client *client, guint32 id,
			       guint32 command, XmmsCtrlV2Outcome expected)
{
	XmmsCtrlV2Reply reply = { { 0 }, NULL };

	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id, command, &reply, 1000), ==, expected);
	g_assert_null(reply.data);
	g_assert_cmpuint(reply.header.length, ==, 0);
}

static void test_v2_independent_query_fair(void)
{
	WakeHarness harness;
	XmmsCtrlV2Client *client;
	gint fd;
	guint32 play_id = 0;
	guint32 version_id = 0;
	guint32 ping_id = 0;

	wake_start(&harness);
	fd = connect_v2(&harness);
	client = xmms_ctrl_v2_client_new(fd);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PLAY, NULL, 0, &play_id));
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_GET_VERSION, NULL, 0, &version_id));
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PING, NULL, 0, &ping_id));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 2, 2000));
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 0);

	expect_int_reply(client, version_id, CMD_GET_VERSION, 0x09a3);
	expect_empty_reply(client, ping_id, CMD_PING,
			   XMMS_CTRL_V2_OUTCOME_OK);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 0);

	g_assert_true(wake_pump_until(&harness, 1, 2000));
	g_assert_cmpuint(wake_action_at(&harness, 0)->command, ==, CMD_PLAY);
	g_mutex_lock(&harness.lock);
	{
		GThread *owner = g_thread_self();

		g_assert_true(harness.action_thread == owner);
	}
	g_mutex_unlock(&harness.lock);
	expect_empty_reply(client, play_id, CMD_PLAY,
			   XMMS_CTRL_V2_OUTCOME_OK);

	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PING, NULL, 0, &ping_id));
	expect_empty_reply(client, ping_id, CMD_PING,
			   XMMS_CTRL_V2_OUTCOME_OK);
	xmms_ctrl_v2_client_free(client);
	wake_stop(&harness);
}

static void test_v2_dependent_operations_ordered(void)
{
	const gchar first[] = "first.mp3";
	const gchar second[] = "second.mp3";
	WakeHarness harness;
	XmmsCtrlV2Client *client;
	gint fd;
	guint32 ids[4] = { 0 };

	wake_start(&harness);
	fd = connect_v2(&harness);
	client = xmms_ctrl_v2_client_new(fd);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PLAYLIST_CLEAR, NULL, 0, &ids[0]));
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PLAYLIST_ADD_URL_STRING, first,
		sizeof (first), &ids[1]));
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PLAYLIST_ADD_URL_STRING, second,
		sizeof (second), &ids[2]));
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PLAYLIST_NEXT, NULL, 0, &ids[3]));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 4, 2000));
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 0);

	g_assert_true(wake_pump_until(&harness, 4, 2000));
	g_assert_cmpuint(wake_action_at(&harness, 0)->command, ==,
			 CMD_PLAYLIST_CLEAR);
	g_assert_cmpuint(wake_action_at(&harness, 1)->command, ==,
			 CMD_PLAYLIST_ADD_URL_STRING);
	g_assert_cmpstr(wake_action_at(&harness, 1)->payload, ==, first);
	g_assert_cmpuint(wake_action_at(&harness, 2)->command, ==,
			 CMD_PLAYLIST_ADD_URL_STRING);
	g_assert_cmpstr(wake_action_at(&harness, 2)->payload, ==, second);
	g_assert_cmpuint(wake_action_at(&harness, 3)->command, ==,
			 CMD_PLAYLIST_NEXT);
	g_mutex_lock(&harness.lock);
	{
		GThread *owner = g_thread_self();

		g_assert_true(harness.action_thread == owner);
	}
	g_mutex_unlock(&harness.lock);

	expect_empty_reply(client, ids[0], CMD_PLAYLIST_CLEAR,
			   XMMS_CTRL_V2_OUTCOME_OK);
	expect_empty_reply(client, ids[1], CMD_PLAYLIST_ADD_URL_STRING,
			   XMMS_CTRL_V2_OUTCOME_OK);
	expect_empty_reply(client, ids[2], CMD_PLAYLIST_ADD_URL_STRING,
			   XMMS_CTRL_V2_OUTCOME_OK);
	expect_empty_reply(client, ids[3], CMD_PLAYLIST_NEXT,
			   XMMS_CTRL_V2_OUTCOME_OK);
	xmms_ctrl_v2_client_free(client);
	wake_stop(&harness);
}

static void test_v2_rejected_action(void)
{
	WakeHarness harness;
	XmmsCtrlV2Client *client;
	gint fd;
	guint32 stop_id = 0;
	guint32 version_id = 0;

	wake_start(&harness);
	g_mutex_lock(&harness.lock);
	harness.reject_next = TRUE;
	g_mutex_unlock(&harness.lock);
	fd = connect_v2(&harness);
	client = xmms_ctrl_v2_client_new(fd);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_STOP, NULL, 0, &stop_id));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 1, 2000));
	g_assert_true(wake_pump_until(&harness, 1, 2000));
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 1);
	expect_empty_reply(client, stop_id, CMD_STOP,
			   XMMS_CTRL_V2_OUTCOME_REJECTED);

	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_GET_VERSION, NULL, 0, &version_id));
	expect_int_reply(client, version_id, CMD_GET_VERSION, 0x09a3);
	xmms_ctrl_v2_client_free(client);
	wake_stop(&harness);
}

static void test_v2_rejects_unknown_command(void)
{
	WakeHarness harness;
	XmmsCtrlV2Client *client;
	gint fd;
	guint32 bad_id = 0;
	guint32 version_id = 0;

	wake_start(&harness);
	fd = connect_v2(&harness);
	client = xmms_ctrl_v2_client_new(fd);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, 999, NULL, 0, &bad_id));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 1, 2000));
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 0);
	expect_empty_reply(client, bad_id, 999,
			   XMMS_CTRL_V2_OUTCOME_REJECTED);

	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_GET_VERSION, NULL, 0, &version_id));
	expect_int_reply(client, version_id, CMD_GET_VERSION, 0x09a3);
	xmms_ctrl_v2_client_free(client);
	wake_stop(&harness);
}

static void test_v2_rejects_event_commands(void)
{
	WakeHarness harness;
	XmmsCtrlV2Client *client;
	gint fd;
	guint32 ids[3] = { 0 };
	guint32 version_id = 0;
	guint i;
	const guint32 commands[3] = {
		CMD_PLAYBACK_STATE, CMD_PLAYBACK_POSITION,
		CMD_SHUTDOWN_EVENT
	};

	wake_start(&harness);
	fd = connect_v2(&harness);
	client = xmms_ctrl_v2_client_new(fd);
	for (i = 0; i < G_N_ELEMENTS(commands); i++)
	{
		g_assert_true(xmms_ctrl_v2_client_send_request(
			client, commands[i], NULL, 0, &ids[i]));
		g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED,
					i + 1, 2000));
		expect_empty_reply(client, ids[i], commands[i],
				   XMMS_CTRL_V2_OUTCOME_REJECTED);
	}
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_GET_VERSION, NULL, 0, &version_id));
	expect_int_reply(client, version_id, CMD_GET_VERSION, 0x09a3);
	xmms_ctrl_v2_client_free(client);
	wake_stop(&harness);
}

static void test_v2_backend_refusal_is_rejected(void)
{
	const gchar request[] = "xmms\0hidden\0value";
	WakeHarness harness;
	XmmsCtrlV2Client *client;
	gint fd;
	guint32 id = 0;

	wake_start(&harness);
	harness.fake.refuse_config_set = TRUE;
	fd = connect_v2(&harness);
	client = xmms_ctrl_v2_client_new(fd);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_CONFIG_SET, request, sizeof (request), &id));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 1, 2000));
	ctrl_dispatch_drain(xmms_ctrl_reactor_outbox(harness.reactor),
			    &wake_ops);
	{
		XmmsCtrlV2Reply reply = { { 0 }, NULL };
		XmmsCtrlStatus status;

		g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
			client, id, CMD_CONFIG_SET, &reply, 1000), ==,
			XMMS_CTRL_V2_OUTCOME_REJECTED);
		g_assert_cmpuint(reply.header.length, ==, sizeof (status));
		memcpy(&status, reply.data, sizeof (status));
		g_assert_cmpuint(status.ok, ==, 0);
		g_free(reply.data);
	}
	xmms_ctrl_v2_client_free(client);
	wake_stop(&harness);
}

void register_ctrlserver_v2_overlap_tests(void);
void register_ctrlserver_v2_overlap_tests(void)
{
	g_test_add_func("/ctrlserver/v2-independent-query-fair",
			test_v2_independent_query_fair);
	g_test_add_func("/ctrlserver/v2-dependent-operations-ordered",
			test_v2_dependent_operations_ordered);
	g_test_add_func("/ctrlserver/v2-rejected-action",
			test_v2_rejected_action);
	g_test_add_func("/ctrlserver/v2-rejects-unknown-command",
			test_v2_rejects_unknown_command);
	g_test_add_func("/ctrlserver/v2-rejects-event-commands",
			test_v2_rejects_event_commands);
	g_test_add_func("/ctrlserver/v2-backend-refusal-rejected",
			test_v2_backend_refusal_is_rejected);
}
