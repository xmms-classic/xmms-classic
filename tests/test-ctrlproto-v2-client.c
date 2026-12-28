#include <errno.h>
#include <glib.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../libxmms/ctrlproto.h"

static void open_pair(gint sv[2])
{
	gint rc = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);

	g_assert_cmpint(rc, ==, 0);
}

static void expect_atomic(volatile gint *field, gint expected)
{
	gint value = g_atomic_int_get(field);

	g_assert_cmpint(value, ==, expected);
}

static gboolean read_request(gint fd, XmmsCtrlV2Reader *reader,
			     XmmsCtrlV2FrameHeader *hdr, gpointer *data)
{
	gint64 deadline = g_get_monotonic_time() + G_USEC_PER_SEC * 2;

	for (;;)
	{
		struct pollfd pfd = { fd, POLLIN, 0 };
		gint64 left = deadline - g_get_monotonic_time();
		gint ready;
		XmmsCtrlReadResult result;

		if (left <= 0)
			return FALSE;
		ready = poll(&pfd, 1, (gint) ((left + 999) / 1000));
		if (ready < 0 && errno == EINTR)
			continue;
		if (ready <= 0)
			return FALSE;
		result = xmms_ctrl_v2_reader_read(reader, fd, hdr, data);
		if (result == XMMS_CTRL_READ_COMPLETE)
			return TRUE;
		if (result == XMMS_CTRL_READ_ERROR)
			return FALSE;
	}
}

static void send_reply(gint fd, guint32 request_id, guint32 command,
		       guint16 flags, const void *payload, guint32 length)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		flags, request_id, command, length
	};

	g_assert_true(xmms_ctrl_v2_send_frame(fd, &header, payload, length));
}

static void test_client_matches_replies_by_id(void)
{
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader req;
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	XmmsCtrlV2Client *client;
	gpointer data = NULL;
	gint sv[2];
	guint32 id1 = 0;
	guint32 id2 = 0;
	gint version = 0x09a3;
	gint pos = 42;

	open_pair(sv);
	client = xmms_ctrl_v2_client_new(sv[0]);
	xmms_ctrl_v2_reader_init(&reader);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_GET_VERSION, NULL, 0, &id1));
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_GET_PLAYLIST_POS, NULL, 0, &id2));
	g_assert_cmpuint(id1, !=, 0);
	g_assert_cmpuint(id2, !=, 0);
	g_assert_cmpuint(id1, !=, id2);

	g_assert_true(read_request(sv[1], &reader, &req, &data));
	g_assert_cmpuint(req.request_id, ==, id1);
	g_assert_cmpuint(req.command, ==, CMD_GET_VERSION);
	g_free(data);
	data = NULL;
	g_assert_true(read_request(sv[1], &reader, &req, &data));
	g_assert_cmpuint(req.request_id, ==, id2);
	g_assert_cmpuint(req.command, ==, CMD_GET_PLAYLIST_POS);
	g_free(data);

	send_reply(sv[1], id2, CMD_GET_PLAYLIST_POS, 0, &pos, sizeof (pos));
	send_reply(sv[1], id1, CMD_GET_VERSION, 0, &version,
		   sizeof (version));

	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id1, CMD_GET_VERSION, &reply, 1000), ==,
		XMMS_CTRL_V2_OUTCOME_OK);
	g_assert_nonnull(reply.data);
	g_assert_cmpint(*(gint *) reply.data, ==, version);
	g_free(reply.data);
	reply.data = NULL;

	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id2, CMD_GET_PLAYLIST_POS, &reply, 1000), ==,
		XMMS_CTRL_V2_OUTCOME_OK);
	g_assert_nonnull(reply.data);
	g_assert_cmpint(*(gint *) reply.data, ==, pos);
	g_free(reply.data);

	xmms_ctrl_v2_client_free(client);
	xmms_ctrl_v2_reader_clear(&reader);
	close(sv[1]);
}

static void test_client_distinguishes_outcomes(void)
{
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader req;
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	XmmsCtrlV2Client *client;
	gpointer data = NULL;
	gint sv[2];
	guint32 id = 0;

	open_pair(sv);
	client = xmms_ctrl_v2_client_new(sv[0]);
	xmms_ctrl_v2_reader_init(&reader);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PLAY, NULL, 0, &id));
	g_assert_true(read_request(sv[1], &reader, &req, &data));
	g_free(data);
	data = NULL;
	send_reply(sv[1], id, CMD_PLAY, XMMS_CTRL_V2_FLAG_REJECTED,
		   NULL, 0);
	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id, CMD_PLAY, &reply, 1000), ==,
		XMMS_CTRL_V2_OUTCOME_REJECTED);
	g_assert_null(reply.data);
	xmms_ctrl_v2_client_free(client);
	xmms_ctrl_v2_reader_clear(&reader);
	close(sv[1]);

	open_pair(sv);
	client = xmms_ctrl_v2_client_new(sv[0]);
	xmms_ctrl_v2_reader_init(&reader);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PLAY, NULL, 0, &id));
	g_assert_true(read_request(sv[1], &reader, &req, &data));
	g_free(data);
	data = NULL;
	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id, CMD_PLAY, &reply, 60), ==,
		XMMS_CTRL_V2_OUTCOME_UNKNOWN);
	xmms_ctrl_v2_client_free(client);
	xmms_ctrl_v2_reader_clear(&reader);
	close(sv[1]);

	open_pair(sv);
	client = xmms_ctrl_v2_client_new(sv[0]);
	close(sv[1]);
	g_assert_cmpint(xmms_ctrl_v2_client_request(
		client, CMD_PLAY, NULL, 0, &reply, 200), ==,
		XMMS_CTRL_V2_OUTCOME_DISCONNECTED);
	g_assert_false(xmms_ctrl_v2_client_is_open(client));
	xmms_ctrl_v2_client_free(client);
}

typedef struct
{
	gint fd;
	volatile gint pos;
	volatile gint length;
	volatile gint actions;
	volatile gint apply_next;
	volatile gint drop_next_reply;
	volatile gint reject_add;
	volatile gint apply_add;
	volatile gint drop_add_reply;
	volatile gint delay_next_until_sync;
	volatile gint pending_next;
	volatile gint stop;
	GThread *thread;
} ScriptedServer;

static void scripted_reply(ScriptedServer *server,
			   const XmmsCtrlV2FrameHeader *req)
{
	if (req->command == CMD_GET_PLAYLIST_POS)
	{
		gint value = g_atomic_int_get(&server->pos);

		send_reply(server->fd, req->request_id, req->command, 0,
			   &value, sizeof (value));
		return;
	}
	if (req->command == CMD_GET_PLAYLIST_LENGTH)
	{
		gint value = g_atomic_int_get(&server->length);

		send_reply(server->fd, req->request_id, req->command, 0,
			   &value, sizeof (value));
		return;
	}
	if (req->command == CMD_PLAYLIST_NEXT)
	{
		gboolean apply = g_atomic_int_get(&server->apply_next);
		gboolean drop = g_atomic_int_get(&server->drop_next_reply);
		gboolean delay = g_atomic_int_get(
			&server->delay_next_until_sync);

		g_atomic_int_inc(&server->actions);
		if (delay)
		{
			g_atomic_int_set(&server->pending_next, 1);
			return;
		}
		if (drop)
		{
			g_atomic_int_set(&server->drop_next_reply, 0);
			if (apply)
				g_atomic_int_inc(&server->pos);
			return;
		}
		if (apply)
			g_atomic_int_inc(&server->pos);
		send_reply(server->fd, req->request_id, req->command, 0,
			   NULL, 0);
		return;
	}
	if (req->command == CMD_SYNC)
	{
		if (g_atomic_int_get(&server->pending_next))
		{
			g_atomic_int_set(&server->pending_next, 0);
			if (g_atomic_int_get(&server->apply_next))
				g_atomic_int_inc(&server->pos);
		}
		send_reply(server->fd, req->request_id, req->command, 0,
			   NULL, 0);
		return;
	}
	if (req->command == CMD_PLAYLIST_ADD_URL_STRING)
	{
		gboolean apply = g_atomic_int_get(&server->apply_add);
		gboolean drop = g_atomic_int_get(&server->drop_add_reply);

		g_atomic_int_inc(&server->actions);
		if (g_atomic_int_get(&server->reject_add))
		{
			send_reply(server->fd, req->request_id, req->command,
				   XMMS_CTRL_V2_FLAG_REJECTED, NULL, 0);
			return;
		}
		if (drop)
		{
			g_atomic_int_set(&server->drop_add_reply, 0);
			if (apply)
				g_atomic_int_inc(&server->length);
			return;
		}
		if (apply)
			g_atomic_int_inc(&server->length);
		send_reply(server->fd, req->request_id, req->command, 0,
			   NULL, 0);
		return;
	}
	send_reply(server->fd, req->request_id, req->command,
		   XMMS_CTRL_V2_FLAG_REJECTED, NULL, 0);
}

static gpointer scripted_main(gpointer data)
{
	ScriptedServer *server = data;
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader req;
	gpointer payload = NULL;

	xmms_ctrl_v2_reader_init(&reader);
	while (!g_atomic_int_get(&server->stop))
	{
		struct pollfd pfd = { server->fd, POLLIN, 0 };
		XmmsCtrlReadResult result;
		gint ready = poll(&pfd, 1, 20);

		if (ready <= 0)
			continue;
		result = xmms_ctrl_v2_reader_read(&reader, server->fd,
						  &req, &payload);
		if (result == XMMS_CTRL_READ_COMPLETE)
		{
			scripted_reply(server, &req);
			g_free(payload);
			payload = NULL;
		}
		else if (result == XMMS_CTRL_READ_ERROR)
			break;
	}
	xmms_ctrl_v2_reader_clear(&reader);
	return NULL;
}

static void start_scripted(ScriptedServer *server, gint sv[2])
{
	memset(server, 0, sizeof (*server));
	open_pair(sv);
	server->fd = sv[1];
	server->thread = g_thread_new("scripted-v2", scripted_main, server);
}

static void stop_scripted(ScriptedServer *server, gint sv[2])
{
	g_atomic_int_set(&server->stop, 1);
	shutdown(server->fd, SHUT_RDWR);
	g_thread_join(server->thread);
	close(server->fd);
	close(sv[0]);
}

static void test_client_reconciles_next_applied(void)
{
	ScriptedServer server;
	XmmsCtrlV2Client *client;
	gboolean applied = FALSE;
	gboolean reconciled = FALSE;
	gint sv[2];

	start_scripted(&server, sv);
	g_atomic_int_set(&server.pos, 3);
	g_atomic_int_set(&server.apply_next, 1);
	g_atomic_int_set(&server.drop_next_reply, 1);
	client = xmms_ctrl_v2_client_new(sv[0]);
	g_assert_cmpint(xmms_ctrl_v2_client_next(
		client, &applied, &reconciled, 80), ==,
		XMMS_CTRL_V2_OUTCOME_UNKNOWN);
	g_assert_true(applied);
	g_assert_true(reconciled);
	expect_atomic(&server.actions, 1);
	expect_atomic(&server.pos, 4);
	xmms_ctrl_v2_client_free(client);
	stop_scripted(&server, sv);
}

static void test_client_reconciles_next_not_applied(void)
{
	ScriptedServer server;
	XmmsCtrlV2Client *client;
	gboolean applied = TRUE;
	gboolean reconciled = TRUE;
	gint sv[2];

	start_scripted(&server, sv);
	g_atomic_int_set(&server.pos, 3);
	g_atomic_int_set(&server.drop_next_reply, 1);
	client = xmms_ctrl_v2_client_new(sv[0]);
	g_assert_cmpint(xmms_ctrl_v2_client_next(
		client, &applied, &reconciled, 80), ==,
		XMMS_CTRL_V2_OUTCOME_UNKNOWN);
	g_assert_false(applied);
	g_assert_true(reconciled);
	expect_atomic(&server.actions, 1);
	expect_atomic(&server.pos, 3);

	g_atomic_int_set(&server.apply_next, 1);
	g_assert_cmpint(xmms_ctrl_v2_client_next(
		client, &applied, &reconciled, 200), ==,
		XMMS_CTRL_V2_OUTCOME_OK);
	g_assert_true(applied);
	g_assert_false(reconciled);
	expect_atomic(&server.actions, 2);
	expect_atomic(&server.pos, 4);
	xmms_ctrl_v2_client_free(client);
	stop_scripted(&server, sv);
}

static void test_client_reconciles_add(void)
{
	ScriptedServer server;
	XmmsCtrlV2Client *client;
	gboolean applied = FALSE;
	gboolean reconciled = FALSE;
	gint sv[2];

	start_scripted(&server, sv);
	g_atomic_int_set(&server.length, 5);
	g_atomic_int_set(&server.apply_add, 1);
	g_atomic_int_set(&server.drop_add_reply, 1);
	client = xmms_ctrl_v2_client_new(sv[0]);
	g_assert_cmpint(xmms_ctrl_v2_client_add(
		client, "track.mp3", &applied, &reconciled, 80), ==,
		XMMS_CTRL_V2_OUTCOME_UNKNOWN);
	g_assert_true(applied);
	g_assert_true(reconciled);
	expect_atomic(&server.actions, 1);
	expect_atomic(&server.length, 6);
	xmms_ctrl_v2_client_free(client);
	stop_scripted(&server, sv);
}

static void test_client_reconciles_after_queued_action(void)
{
	ScriptedServer server;
	XmmsCtrlV2Client *client;
	gboolean applied = FALSE;
	gboolean reconciled = FALSE;
	gint sv[2];

	start_scripted(&server, sv);
	g_atomic_int_set(&server.pos, 3);
	g_atomic_int_set(&server.apply_next, 1);
	g_atomic_int_set(&server.delay_next_until_sync, 1);
	client = xmms_ctrl_v2_client_new(sv[0]);
	g_assert_cmpint(xmms_ctrl_v2_client_next(
		client, &applied, &reconciled, 60), ==,
		XMMS_CTRL_V2_OUTCOME_UNKNOWN);
	g_assert_true(applied);
	g_assert_true(reconciled);
	expect_atomic(&server.actions, 1);
	expect_atomic(&server.pos, 4);
	xmms_ctrl_v2_client_free(client);
	stop_scripted(&server, sv);
}

static void test_client_add_rejected(void)
{
	ScriptedServer server;
	XmmsCtrlV2Client *client;
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	gboolean applied = TRUE;
	gboolean reconciled = TRUE;
	gint sv[2];

	start_scripted(&server, sv);
	g_atomic_int_set(&server.length, 5);
	g_atomic_int_set(&server.reject_add, 1);
	client = xmms_ctrl_v2_client_new(sv[0]);
	g_assert_cmpint(xmms_ctrl_v2_client_add(
		client, "track.mp3", &applied, &reconciled, 200), ==,
		XMMS_CTRL_V2_OUTCOME_REJECTED);
	g_assert_false(applied);
	g_assert_false(reconciled);
	expect_atomic(&server.actions, 1);
	expect_atomic(&server.length, 5);
	g_assert_cmpint(xmms_ctrl_v2_client_request(
		client, CMD_GET_PLAYLIST_LENGTH, NULL, 0, &reply, 200), ==,
		XMMS_CTRL_V2_OUTCOME_OK);
	g_assert_cmpint(*(gint *) reply.data, ==, 5);
	g_free(reply.data);
	xmms_ctrl_v2_client_free(client);
	stop_scripted(&server, sv);
}

void register_ctrlproto_v2_client_tests(void);
void register_ctrlproto_v2_client_tests(void)
{
	g_test_add_func("/ctrlproto/v2-client-matches-replies-by-id",
			test_client_matches_replies_by_id);
	g_test_add_func("/ctrlproto/v2-client-outcomes",
			test_client_distinguishes_outcomes);
	g_test_add_func("/ctrlproto/v2-client-reconciles-next-applied",
			test_client_reconciles_next_applied);
	g_test_add_func("/ctrlproto/v2-client-reconciles-next-not-applied",
			test_client_reconciles_next_not_applied);
	g_test_add_func("/ctrlproto/v2-client-reconciles-add",
			test_client_reconciles_add);
	g_test_add_func("/ctrlproto/v2-client-reconciles-queued-action",
			test_client_reconciles_after_queued_action);
	g_test_add_func("/ctrlproto/v2-client-add-rejected",
			test_client_add_rejected);
}
