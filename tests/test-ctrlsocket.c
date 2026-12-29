#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include "xmms.h"
#include "controlsocket.h"
#include "control_backend.h"
#include "control_dispatch.h"
#include "controlsocket_internal.h"
#include "libxmms/xmmsctrl_internal.h"

#include "test-ctrlserver-support.h"

/*
 * Drives the production controlsocket.c over a real AF_UNIX socket: the
 * static ctrl_dispatch_ops table, the CMD_VIS_FRAME branch and the
 * main-context owner wake are the production ones; player state and
 * the queue hooks are stubs.
 */

#define TEST_POSITION 42

Config cfg;
Skin *skin = NULL;

static FakeBackend fake;
static XmmsCtrlBackend test_backend;

static gint run_packet_calls;
static gint serve_extended_calls;
static gint run_extended_calls;
static gint quit_calls;
static gint last_command;

static void reset_counters(void)
{
	g_atomic_int_set(&run_packet_calls, 0);
	g_atomic_int_set(&serve_extended_calls, 0);
	g_atomic_int_set(&run_extended_calls, 0);
	g_atomic_int_set(&quit_calls, 0);
	g_atomic_int_set(&last_command, 0);
	memset(&fake, 0, sizeof (fake));
}

/* Player state read by ctrlsocket_reply_inline(). */
gboolean get_input_playing(void) { return TRUE; }
gboolean get_input_paused(void) { return FALSE; }
int input_get_time(void) { return -1; }
void input_get_volume(int *left, int *right) { *left = *right = 50; }
gint get_playlist_position(void) { return TEST_POSITION; }
gint get_playlist_length(void) { return 3; }
gchar *playlist_get_filename(gint pos)
{
	return g_strdup_printf("/tmp/track-%d.ogg", pos);
}
gchar *playlist_get_songtitle(gint pos)
{
	return g_strdup_printf("Track %d", pos);
}
gint playlist_get_songtime(gint pos) { return pos; }
void mainwin_get_song_info(int *rate, int *freq, int *chn)
{
	*rate = 44100;
	*freq = 44100;
	*chn = 2;
}
gfloat equalizerwin_get_preamp(void) { return 0.0; }
gfloat equalizerwin_get_band(gint band) { return (gfloat) band; }
gint get_playlist_queue_length(void) { return 0; }
int playlist_get_playqueue_position_from_playlist_position(int pos)
{
	return pos;
}
int playlist_get_playlist_position_from_playqueue_position(int pos)
{
	return pos;
}
void mainwin_quit_cb(void) { g_atomic_int_add(&quit_calls, 1); }

/* The queue and extended-command hooks behind ctrl_dispatch_ops. */
gboolean ctrlsocket_run_packet(PacketNode *pkt)
{
	g_atomic_int_add(&run_packet_calls, 1);
	g_atomic_int_set(&last_command, pkt->hdr.command);
	return pkt->hdr.command == CMD_QUIT;
}
XmmsCtrlServeResult ctrlsocket_run_extended(PacketNode *pkt,
					    GByteArray **reply)
{
	g_atomic_int_add(&run_extended_calls, 1);
	g_atomic_int_set(&last_command, pkt->hdr.command);
	*reply = g_byte_array_new();
	g_byte_array_append(*reply, (const guint8 *) "extended", 8);
	return XMMS_CTRL_SERVE_CLOSE;
}
XmmsCtrlServeResult ctrlsocket_handle_registration(PacketNode *pkt,
						   GByteArray **reply)
{
	g_atomic_int_add(&serve_extended_calls, 1);
	g_atomic_int_set(&last_command, pkt->hdr.command);
	*reply = g_byte_array_new();
	g_byte_array_append(*reply, (const guint8 *) "registered", 10);
	return XMMS_CTRL_SERVE_KEEP_OPEN;
}
void ctrlsocket_registration_replied(gint fd) { (void) fd; }

/* The backend controlsocket.c passes to xmms_ctrl_process_packet(). */
const XmmsCtrlBackend *ctrlsocket_backend(void) { return &test_backend; }
void ctrlsocket_backend_init(XmmsCtrlOutbox *outbox) { (void) outbox; }
void ctrlsocket_backend_shutdown_notify(void) {}
void ctrlsocket_backend_client_closed(gint fd) { (void) fd; }
gboolean ctrlsocket_vis_stream_subscribe(
	gint fd, guint32 request_id, const XmmsCtrlVisStreamRequest *request)
{
	(void) fd; (void) request_id; (void) request;
	return FALSE;
}
void ctrlsocket_vis_stream_tick(void) {}
gint ctrlsocket_vis_stream_wait_ms(void) { return -1; }
void ctrlsocket_backend_shutdown(void) {}
void ctrlsocket_backend_reap(void) {}

static void socket_up(void)
{
	cfg.allow_multiple_instances = TRUE;
	g_assert_true(setup_ctrlsocket());
	start_ctrlsocket();
}

static void socket_down(void)
{
	cleanup_ctrlsocket();
}

static gint client_connect(void)
{
	struct sockaddr_un addr;
	struct timeval timeout = { 5, 0 };
	gsize length;
	gint fd;
	gint rc;

	length = xmms_ctrl_socket_address(ctrlsocket_get_session_id(), &addr);
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(fd, >=, 0);
	rc = setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout,
			sizeof (timeout));
	g_assert_cmpint(rc, ==, 0);
	rc = connect(fd, (struct sockaddr *) &addr, length);
	g_assert_cmpint(rc, ==, 0);
	return fd;
}

static void expect_reply(gint fd, ServerPktHeader *hdr, gpointer *data)
{
	gpointer payload = NULL;

	g_assert_true(xmms_ctrl_recv_reply(fd, hdr, &payload));
	if (data)
		*data = payload;
	else
		g_free(payload);
}

static void expect_ack(gint fd)
{
	ServerPktHeader hdr;
	gpointer payload = (gpointer) 0x1;

	expect_reply(fd, &hdr, &payload);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(payload);
}

static void expect_no_reply(gint fd, gint timeout_ms)
{
	struct timeval timeout = { 0, timeout_ms * 1000 };
	struct timeval steady = { 5, 0 };
	ServerPktHeader hdr;
	gpointer payload = NULL;
	gint rc;

	rc = setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout,
			sizeof (timeout));
	g_assert_cmpint(rc, ==, 0);
	g_assert_false(xmms_ctrl_recv_reply(fd, &hdr, &payload));
	g_assert_null(payload);
	rc = setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &steady,
			sizeof (steady));
	g_assert_cmpint(rc, ==, 0);
}

static void pump_owner(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static gint expect_position_reply(gint fd)
{
	ServerPktHeader hdr;
	gpointer payload = NULL;
	gint position = -1;

	expect_reply(fd, &hdr, &payload);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (gint));
	memcpy(&position, payload, sizeof (position));
	g_free(payload);
	return position;
}

static void test_inline_reply_reaches_client(void)
{
	gint count;
	gint fd;

	reset_counters();
	socket_up();
	fd = client_connect();

	send_request(fd, CMD_GET_PLAYLIST_POS, NULL, 0);
	g_assert_cmpint(expect_position_reply(fd), ==, TEST_POSITION);
	count = g_atomic_int_get(&run_packet_calls);
	g_assert_cmpint(count, ==, 0);
	count = g_atomic_int_get(&serve_extended_calls);
	g_assert_cmpint(count, ==, 0);

	close(fd);
	socket_down();
}

static void test_owner_context_drains_queued_packets(void)
{
	gint count;
	gint fd;

	reset_counters();
	socket_up();

	/* One request per connection: the enqueue acknowledgement closes the
	 * server side, so CMD_QUIT needs its own connection. */
	fd = client_connect();
	send_request(fd, CMD_PLAY, NULL, 0);
	expect_ack(fd);
	pump_owner();
	count = g_atomic_int_get(&run_packet_calls);
	g_assert_cmpint(count, ==, 1);
	count = g_atomic_int_get(&last_command);
	g_assert_cmpint(count, ==, CMD_PLAY);
	count = g_atomic_int_get(&quit_calls);
	g_assert_cmpint(count, ==, 0);
	close(fd);

	fd = client_connect();
	send_request(fd, CMD_QUIT, NULL, 0);
	expect_ack(fd);
	pump_owner();
	count = g_atomic_int_get(&run_packet_calls);
	g_assert_cmpint(count, ==, 2);
	count = g_atomic_int_get(&quit_calls);
	g_assert_cmpint(count, ==, 1);
	close(fd);

	socket_down();
}

static void test_vis_frame_served_without_drain(void)
{
	XmmsCtrlVisRequest request = {
		XMMS_CTRL_VIS_WANT_PCM | XMMS_CTRL_VIS_WANT_FREQ, 2, 1, 0
	};
	XmmsCtrlVisFrame frame;
	ServerPktHeader hdr;
	gpointer payload = NULL;
	gint count;
	gint fd;

	reset_counters();
	socket_up();
	fd = client_connect();

	send_request(fd, CMD_VIS_FRAME, &request, sizeof (request));
	expect_reply(fd, &hdr, &payload);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (frame));
	g_assert_cmpuint(fake.vis_request.wants, ==, request.wants);
	g_assert_cmpuint(fake.vis_request.pcm_channels, ==, 2);
	count = g_atomic_int_get(&serve_extended_calls);
	g_assert_cmpint(count, ==, 0);
	count = g_atomic_int_get(&run_extended_calls);
	g_assert_cmpint(count, ==, 0);
	count = g_atomic_int_get(&run_packet_calls);
	g_assert_cmpint(count, ==, 0);
	g_free(payload);

	close(fd);
	socket_down();
}

static void test_registration_and_extended_drain(void)
{
	const char identity[] = "controlsocket-test";
	ServerPktHeader hdr;
	gpointer payload = NULL;
	gint count;
	gint fd;
	gint fence;

	reset_counters();
	socket_up();

	fd = client_connect();
	send_request(fd, CMD_CLIENT_REGISTER, identity, sizeof (identity));
	expect_reply(fd, &hdr, &payload);
	g_assert_cmpuint(hdr.data_length, ==, 10);
	g_assert_cmpmem(payload, hdr.data_length, "registered", 10);
	count = g_atomic_int_get(&serve_extended_calls);
	g_assert_cmpint(count, ==, 1);
	count = g_atomic_int_get(&last_command);
	g_assert_cmpint(count, ==, CMD_CLIENT_REGISTER);
	g_free(payload);
	payload = NULL;
	close(fd);

	/* The extended command queues silently.  The reactor accepts one
	 * connection per poll iteration, so the inline reply on the fence
	 * connection proves the extended request was routed first. */
	fd = client_connect();
	send_request(fd, CMD_PLUGIN_LIST, NULL, 0);
	fence = client_connect();
	send_request(fence, CMD_GET_PLAYLIST_POS, NULL, 0);
	g_assert_cmpint(expect_position_reply(fence), ==, TEST_POSITION);
	close(fence);
	expect_no_reply(fd, 150);

	pump_owner();
	count = g_atomic_int_get(&run_extended_calls);
	g_assert_cmpint(count, ==, 1);
	count = g_atomic_int_get(&last_command);
	g_assert_cmpint(count, ==, CMD_PLUGIN_LIST);
	expect_reply(fd, &hdr, &payload);
	g_assert_cmpuint(hdr.data_length, ==, 8);
	g_assert_cmpmem(payload, hdr.data_length, "extended", 8);
	g_free(payload);
	close(fd);

	socket_down();
}

static void test_playlist_completion_acks(void)
{
	gint count;
	gint fd;
	gint fence;

	reset_counters();
	socket_up();

	fd = client_connect();
	send_request(fd, CMD_PLAYLIST_ADD, "entry", 5);
	fence = client_connect();
	send_request(fence, CMD_GET_PLAYLIST_POS, NULL, 0);
	g_assert_cmpint(expect_position_reply(fence), ==, TEST_POSITION);
	close(fence);
	expect_no_reply(fd, 150);
	count = g_atomic_int_get(&run_packet_calls);
	g_assert_cmpint(count, ==, 0);

	pump_owner();
	count = g_atomic_int_get(&run_packet_calls);
	g_assert_cmpint(count, ==, 1);
	count = g_atomic_int_get(&last_command);
	g_assert_cmpint(count, ==, CMD_PLAYLIST_ADD);
	expect_ack(fd);
	close(fd);

	fd = client_connect();
	send_request(fd, CMD_PLAYLIST_ADD, "entry", 5);
	fence = client_connect();
	send_request(fence, CMD_GET_PLAYLIST_POS, NULL, 0);
	g_assert_cmpint(expect_position_reply(fence), ==, TEST_POSITION);
	close(fence);
	expect_no_reply(fd, 150);

	pump_owner();
	count = g_atomic_int_get(&run_packet_calls);
	g_assert_cmpint(count, ==, 2);
	expect_ack(fd);
	close(fd);

	socket_down();
}

int main(int argc, char **argv)
{
	gchar *instance = g_strdup_printf("test-%d", getpid());

	g_test_init(&argc, &argv, NULL);
	/* Abstract mode plus a per-run instance name keeps the test socket
	 * clear of a real player holding the xmms-classic session. */
	g_setenv("XMMS_SOCKET_ABSTRACT", "1", TRUE);
	g_setenv("SNAP_INSTANCE_NAME", instance, TRUE);
	g_free(instance);
	test_backend = fake_backend(&fake);

	g_test_add_func("/controlsocket/inline-reply",
			test_inline_reply_reaches_client);
	g_test_add_func("/controlsocket/drain-runs-queued-packet",
			test_owner_context_drains_queued_packets);
	g_test_add_func("/controlsocket/vis-frame-served-without-drain",
			test_vis_frame_served_without_drain);
	g_test_add_func("/controlsocket/registration-and-extended-drain",
			test_registration_and_extended_drain);
	g_test_add_func("/controlsocket/playlist-completion-acks",
			test_playlist_completion_acks);
	return g_test_run();
}
