#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../libxmms/ctrlproto.h"
#include "ctrlproto-test-support.h"

static gsize read_exact(int fd, void *buf, size_t length)
{
	gsize done = 0;
	ssize_t got;

	while (done < length)
	{
		got = read(fd, (char *)buf + done, length - done);
		if (got <= 0)
			break;
		done += got;
	}
	return done;
}

static void test_layout_is_frozen(void)
{
	g_assert_cmpuint(sizeof(ClientPktHeader), ==, 8);
	g_assert_cmpuint(sizeof(ServerPktHeader), ==, 8);
	g_assert_cmpuint(offsetof(ClientPktHeader, version), ==, 0);
	g_assert_cmpuint(offsetof(ClientPktHeader, command), ==, 2);
	g_assert_cmpuint(offsetof(ClientPktHeader, data_length), ==, 4);
	g_assert_cmpuint(offsetof(ServerPktHeader, version), ==, 0);
	g_assert_cmpuint(offsetof(ServerPktHeader, data_length), ==, 4);

	g_assert_cmpint(CMD_GET_VERSION, ==, 0);
	g_assert_cmpint(CMD_PLAYLIST_ADD, ==, 1);
	g_assert_cmpint(CMD_PLAY, ==, 2);
	g_assert_cmpint(CMD_STOP, ==, 4);
	g_assert_cmpint(CMD_PING, ==, 31);
	g_assert_cmpint(CMD_QUIT, ==, 49);
	g_assert_cmpint(CMD_PLAYLIST_INS_URL_STRING, ==, 50);
	g_assert_cmpint(CMD_GET_PLAYLIST_POS_FROM_PLAYQUEUE_POS, ==, 60);
}

static void test_request_bytes(void)
{
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
	const unsigned char expected[] = { 0x01, 0x00, 0x1f, 0x00,
					   0x00, 0x00, 0x00, 0x00 };
#endif
	unsigned char bytes[8];
	int sv[2];

	ctrlproto_open_pair(sv);
	g_assert_true(xmms_ctrl_send_request(sv[0], CMD_PING, NULL, 0));
	g_assert_cmpuint(read_exact(sv[1], bytes, sizeof (bytes)), ==, sizeof (bytes));
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
	g_assert_cmpmem(bytes, sizeof (bytes), expected, sizeof (expected));
#endif
	ctrlproto_close_pair(sv);
}

static void test_request_payload_round_trip(void)
{
	unsigned char payload[12];
	ClientPktHeader hdr;
	gpointer data = NULL;
	gsize i;
	int sv[2];

	for (i = 0; i < sizeof (payload); i++)
		payload[i] = i + 1;

	ctrlproto_open_pair(sv);
	g_assert_true(xmms_ctrl_send_request(sv[0], CMD_PLAYLIST_ADD,
					     payload, sizeof (payload)));
	g_assert_true(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.version, ==, XMMS_PROTOCOL_VERSION);
	g_assert_cmpuint(hdr.command, ==, CMD_PLAYLIST_ADD);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (payload));
	g_assert_nonnull(data);
	g_assert_cmpmem(data, hdr.data_length, payload, sizeof (payload));
	g_free(data);
	ctrlproto_close_pair(sv);
}

static void test_reply_padding_stays_zero(void)
{
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
	const unsigned char expected[] = { 0x01, 0x00, 0x00, 0x00,
					   0x04, 0x00, 0x00, 0x00,
					   0xaa, 0xbb, 0xcc, 0xdd };
#endif
	unsigned char bytes[12];
	unsigned char payload[] = { 0xaa, 0xbb, 0xcc, 0xdd };
	int sv[2];

	ctrlproto_open_pair(sv);
	g_assert_true(xmms_ctrl_send_reply(sv[0], payload, sizeof (payload)));
	g_assert_cmpuint(read_exact(sv[1], bytes, sizeof (bytes)), ==, sizeof (bytes));
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
	g_assert_cmpmem(bytes, sizeof (bytes), expected, sizeof (expected));
#endif
	ctrlproto_close_pair(sv);
}

static void test_ack_is_empty_reply(void)
{
	ServerPktHeader hdr;
	gpointer data = (gpointer) 0x1;
	unsigned char byte;
	ssize_t got;
	int sv[2];

	ctrlproto_open_pair(sv);
	g_assert_true(xmms_ctrl_send_ack(sv[0]));
	g_assert_true(xmms_ctrl_recv_reply(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.version, ==, XMMS_PROTOCOL_VERSION);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(data);

	errno = 0;
	got = recv(sv[1], &byte, 1, MSG_DONTWAIT);
	g_assert_cmpint(got, ==, -1);
	g_assert_cmpint(errno, ==, EAGAIN);
	ctrlproto_close_pair(sv);
}

static void test_string_keeps_nul(void)
{
	const char string[] = "skin";
	ClientPktHeader hdr;
	gpointer data = NULL;
	int sv[2];

	ctrlproto_open_pair(sv);
	g_assert_true(xmms_ctrl_send_request(sv[0], CMD_SET_SKIN,
					     string, strlen(string) + 1));
	g_assert_true(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.data_length, ==, strlen(string) + 1);
	g_assert_cmpmem(data, hdr.data_length, string, strlen(string) + 1);
	g_assert_cmpint(((char *) data)[hdr.data_length - 1], ==, '\0');
	g_free(data);
	ctrlproto_close_pair(sv);
}

static void test_truncated_header_is_rejected(void)
{
	ClientPktHeader hdr;
	gpointer data = (gpointer) 0x1;
	ssize_t written;
	int sv[2];

	ctrlproto_open_pair(sv);
	written = write(sv[0], "abc", 3);
	g_assert_cmpint(written, ==, 3);
	shutdown(sv[0], SHUT_WR);
	g_assert_false(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_null(data);
	ctrlproto_close_pair(sv);
}

static void test_truncated_payload_is_rejected(void)
{
	ClientPktHeader hdr = { XMMS_PROTOCOL_VERSION, CMD_PING, 8 };
	gpointer data = (gpointer) 0x1;
	ssize_t written;
	int sv[2];

	ctrlproto_open_pair(sv);
	written = write(sv[0], &hdr, sizeof (hdr));
	g_assert_cmpint(written, ==, sizeof (hdr));
	written = write(sv[0], "abc", 3);
	g_assert_cmpint(written, ==, 3);
	shutdown(sv[0], SHUT_WR);
	g_assert_false(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_null(data);
	ctrlproto_close_pair(sv);
}

static void test_large_payload(void)
{
	guchar *payload;
	ClientPktHeader hdr;
	gpointer data = NULL;
	gsize i;
	int sv[2];

	payload = g_malloc(64 * 1024);
	for (i = 0; i < 64 * 1024; i++)
		payload[i] = (guchar) (i * 7);

	ctrlproto_open_pair(sv);
	g_assert_true(xmms_ctrl_send_request(sv[0], CMD_PLAYLIST_ADD,
					     payload, 64 * 1024));
	g_assert_true(xmms_ctrl_recv_request(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.data_length, ==, 64 * 1024);
	g_assert_cmpmem(data, hdr.data_length, payload, 64 * 1024);
	g_free(data);
	g_free(payload);
	ctrlproto_close_pair(sv);
}


static void test_incremental_reader_waits_for_partial_header(void)
{
	ClientPktHeader sent = { XMMS_PROTOCOL_VERSION, CMD_PING, 3 };
	ClientPktHeader hdr;
	XmmsCtrlRequestReader reader;
	XmmsCtrlReadResult result;
	gpointer data = (gpointer) 0x1;
	ssize_t written;
	int sv[2];

	ctrlproto_open_pair(sv);
	xmms_ctrl_request_reader_init(&reader);
	written = write(sv[0], &sent, 3);
	g_assert_cmpint(written, ==, 3);
	result = xmms_ctrl_request_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_INCOMPLETE);
	g_assert_null(data);

	written = write(sv[0], (const char *) &sent + 3,
			sizeof (sent) - 3);
	g_assert_cmpint(written, ==, sizeof (sent) - 3);
	written = write(sv[0], "abc", 3);
	g_assert_cmpint(written, ==, 3);
	result = xmms_ctrl_request_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_COMPLETE);
	g_assert_cmpuint(hdr.command, ==, CMD_PING);
	g_assert_cmpuint(hdr.data_length, ==, 3);
	g_assert_nonnull(data);
	g_assert_cmpmem(data, 3, "abc", 3);
	g_free(data);
	xmms_ctrl_request_reader_clear(&reader);
	ctrlproto_close_pair(sv);
}

static void test_incremental_reader_waits_for_partial_payload(void)
{
	ClientPktHeader sent = { XMMS_PROTOCOL_VERSION, CMD_PLAYLIST_ADD, 4 };
	ClientPktHeader hdr;
	XmmsCtrlRequestReader reader;
	XmmsCtrlReadResult result;
	gpointer data = (gpointer) 0x1;
	ssize_t written;
	int sv[2];

	ctrlproto_open_pair(sv);
	xmms_ctrl_request_reader_init(&reader);
	written = write(sv[0], &sent, sizeof (sent));
	g_assert_cmpint(written, ==, sizeof (sent));
	written = write(sv[0], "ab", 2);
	g_assert_cmpint(written, ==, 2);
	result = xmms_ctrl_request_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_INCOMPLETE);
	g_assert_null(data);

	written = write(sv[0], "cd", 2);
	g_assert_cmpint(written, ==, 2);
	result = xmms_ctrl_request_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_COMPLETE);
	g_assert_cmpuint(hdr.command, ==, CMD_PLAYLIST_ADD);
	g_assert_cmpuint(hdr.data_length, ==, 4);
	g_assert_nonnull(data);
	g_assert_cmpmem(data, 4, "abcd", 4);
	g_free(data);
	xmms_ctrl_request_reader_clear(&reader);
	ctrlproto_close_pair(sv);
}

static void test_incremental_reader_rejects_oversized_payload(void)
{
	ClientPktHeader sent = { XMMS_PROTOCOL_VERSION, CMD_PLAYLIST_ADD,
				 XMMS_CTRL_MAX_PAYLOAD + 1 };
	ClientPktHeader hdr;
	XmmsCtrlRequestReader reader;
	XmmsCtrlReadResult result;
	gpointer data = (gpointer) 0x1;
	ssize_t written;
	int sv[2];

	ctrlproto_open_pair(sv);
	xmms_ctrl_request_reader_init(&reader);
	written = write(sv[0], &sent, sizeof (sent));
	g_assert_cmpint(written, ==, sizeof (sent));
	result = xmms_ctrl_request_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_ERROR);
	g_assert_null(data);
	xmms_ctrl_request_reader_clear(&reader);
	ctrlproto_close_pair(sv);
}

static void test_request_deadline_rejects_partial_header(void)
{
	ClientPktHeader sent = { XMMS_PROTOCOL_VERSION, CMD_PING, 0 };
	ClientPktHeader hdr;
	gpointer data = (gpointer) 0x1;
	ssize_t written;
	int sv[2];

	ctrlproto_open_pair(sv);
	written = write(sv[0], &sent, 3);
	g_assert_cmpint(written, ==, 3);
	g_assert_false(xmms_ctrl_recv_request_timeout(sv[1], &hdr, &data, 50));
	g_assert_null(data);
	ctrlproto_close_pair(sv);
}

static void test_request_deadline_rejects_partial_payload(void)
{
	ClientPktHeader sent = { XMMS_PROTOCOL_VERSION, CMD_PING, 8 };
	ClientPktHeader hdr;
	gpointer data = (gpointer) 0x1;
	ssize_t written;
	int sv[2];

	ctrlproto_open_pair(sv);
	written = write(sv[0], &sent, sizeof (sent));
	g_assert_cmpint(written, ==, sizeof (sent));
	written = write(sv[0], "abc", 3);
	g_assert_cmpint(written, ==, 3);
	g_assert_false(xmms_ctrl_recv_request_timeout(sv[1], &hdr, &data, 50));
	g_assert_null(data);
	ctrlproto_close_pair(sv);
}

static void test_append_reply_matches_wire_frames(void)
{
	const guint8 payload[] = { 1, 2, 3, 4, 5 };
	guint8 expected[sizeof (ServerPktHeader) + sizeof (payload) +
			sizeof (ServerPktHeader)];
	GByteArray *buffer = g_byte_array_new();
	int sv[2];

	ctrlproto_open_pair(sv);
	g_assert_true(xmms_ctrl_send_reply(sv[0], payload, sizeof (payload)));
	g_assert_true(xmms_ctrl_send_ack(sv[0]));
	g_assert_cmpuint(read_exact(sv[1], expected, sizeof (expected)), ==,
			 sizeof (expected));
	xmms_ctrl_append_reply(buffer, payload, sizeof (payload));
	xmms_ctrl_append_reply(buffer, NULL, 0);
	g_assert_cmpuint(buffer->len, ==, sizeof (expected));
	g_assert_cmpmem(buffer->data, buffer->len, expected,
			sizeof (expected));
	g_byte_array_free(buffer, TRUE);
	ctrlproto_close_pair(sv);
}

static void test_enqueue_then_completion_acks_stay_ordered(void)
{
	ServerPktHeader hdr;
	gpointer data = (gpointer) 0x1;
	int sv[2];

	ctrlproto_open_pair(sv);
	g_assert_true(xmms_ctrl_send_ack(sv[0]));
	g_assert_true(xmms_ctrl_send_ack(sv[0]));

	g_assert_true(xmms_ctrl_recv_reply(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(data);
	data = (gpointer) 0x1;
	g_assert_true(xmms_ctrl_recv_reply(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(data);
	ctrlproto_close_pair(sv);
}

static void test_extended_reply_has_no_trailing_ack(void)
{
	unsigned char payload[] = { 0x10, 0x20, 0x30 };
	unsigned char byte;
	ServerPktHeader hdr;
	gpointer data = NULL;
	ssize_t got;
	int sv[2];

	ctrlproto_open_pair(sv);
	g_assert_true(xmms_ctrl_send_reply(sv[0], payload, sizeof (payload)));
	g_assert_true(xmms_ctrl_recv_reply(sv[1], &hdr, &data));
	g_assert_cmpuint(hdr.data_length, ==, sizeof (payload));
	g_assert_cmpmem(data, hdr.data_length, payload, sizeof (payload));
	g_free(data);

	errno = 0;
	got = recv(sv[1], &byte, 1, MSG_DONTWAIT);
	g_assert_cmpint(got, ==, -1);
	g_assert_cmpint(errno, ==, EAGAIN);
	ctrlproto_close_pair(sv);
}

static void test_write_all_tolerates_peer_close_quietly(void)
{
	unsigned char byte = 0;
	int sv[2];

	ctrlproto_open_pair(sv);
	close(sv[1]);
	sv[1] = -1;
	/* Cancellation-aware callers treat a closed peer as an expected
	   disconnect: the write fails without a fatal warning. */
	g_assert_cmpint(xmms_ctrl_write_all_tolerate_peer_close(
				sv[0], &byte, sizeof (byte)), ==, -1);
	close(sv[0]);
}

static void test_write_all_warns_on_peer_close(void)
{
	if (g_test_subprocess())
	{
		unsigned char byte = 0;
		int sv[2];

		signal(SIGPIPE, SIG_IGN);
		ctrlproto_open_pair(sv);
		close(sv[1]);
		sv[1] = -1;
		/* The default writer keeps peer closure visible as a warning. */
		xmms_ctrl_write_all(sv[0], &byte, sizeof (byte));
		close(sv[0]);
		return;
	}
	g_test_trap_subprocess(NULL, 0, 0);
	g_test_trap_assert_failed();
	g_test_trap_assert_stderr("*xmms_ctrl_write_all()*");
}

static void test_reply_after_peer_close_fails_quietly(void)
{
	const unsigned char payload[] = { 0x10, 0x20, 0x30 };
	unsigned char echoed[sizeof (payload)];
	int sv[2];

	ctrlproto_open_pair(sv);
	/* Normal reply still delivers. */
	g_assert_true(xmms_ctrl_send_reply(sv[0], payload, sizeof (payload)));
	g_assert_cmpuint(read_exact(sv[1], echoed, sizeof (echoed)), ==,
			 sizeof (echoed));
	close(sv[1]);
	sv[1] = -1;
	/* Late reply after the peer closed: failure, but no warning. */
	g_assert_false(xmms_ctrl_send_reply(sv[0], payload,
					    sizeof (payload)));
	close(sv[0]);
}

static void test_write_all_warns_on_real_failure(void)
{
	if (g_test_subprocess())
	{
		unsigned char byte = 0;
		int fds[2];
		int pipe_rc = pipe(fds);

		g_assert_cmpint(pipe_rc, ==, 0);
		/* The read end rejects writes with EBADF: a real transport
		   failure that must stay visible. */
		xmms_ctrl_write_all(fds[0], &byte, sizeof (byte));
		close(fds[0]);
		close(fds[1]);
		return;
	}
	g_test_trap_subprocess(NULL, 0, 0);
	g_test_trap_assert_failed();
	g_test_trap_assert_stderr("*xmms_ctrl_write_all()*");
}

void register_ctrlproto_wire_tests(void);
void register_ctrlproto_v2_tests(void);
void register_ctrlproto_v2_stash_tests(void);
void register_ctrlproto_v2_client_tests(void);

int main(int argc, char **argv)
{
	signal(SIGPIPE, SIG_IGN);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ctrlproto/layout-is-frozen", test_layout_is_frozen);
	g_test_add_func("/ctrlproto/request-bytes", test_request_bytes);
	g_test_add_func("/ctrlproto/request-payload-round-trip",
			test_request_payload_round_trip);
	g_test_add_func("/ctrlproto/reply-padding-stays-zero",
			test_reply_padding_stays_zero);
	g_test_add_func("/ctrlproto/ack-is-empty-reply", test_ack_is_empty_reply);
	g_test_add_func("/ctrlproto/enqueue-then-completion-acks",
			test_enqueue_then_completion_acks_stay_ordered);
	g_test_add_func("/ctrlproto/extended-reply-no-trailing-ack",
			test_extended_reply_has_no_trailing_ack);
	g_test_add_func("/ctrlproto/string-keeps-nul", test_string_keeps_nul);
	g_test_add_func("/ctrlproto/truncated-header-is-rejected",
			test_truncated_header_is_rejected);
	g_test_add_func("/ctrlproto/truncated-payload-is-rejected",
			test_truncated_payload_is_rejected);
	g_test_add_func("/ctrlproto/large-payload", test_large_payload);
	g_test_add_func("/ctrlproto/incremental-reader-partial-header",
			test_incremental_reader_waits_for_partial_header);
	g_test_add_func("/ctrlproto/incremental-reader-partial-payload",
			test_incremental_reader_waits_for_partial_payload);
	g_test_add_func("/ctrlproto/incremental-reader-oversized-payload",
			test_incremental_reader_rejects_oversized_payload);
	g_test_add_func("/ctrlproto/request-deadline-header",
			test_request_deadline_rejects_partial_header);
	g_test_add_func("/ctrlproto/request-deadline-payload",
			test_request_deadline_rejects_partial_payload);
	g_test_add_func("/ctrlproto/append-reply-frame",
			test_append_reply_matches_wire_frames);
	g_test_add_func("/ctrlproto/write-all-tolerates-peer-close-quietly",
			test_write_all_tolerates_peer_close_quietly);
	g_test_add_func("/ctrlproto/write-all-warns-on-peer-close",
			test_write_all_warns_on_peer_close);
	g_test_add_func("/ctrlproto/reply-after-peer-close-fails-quietly",
			test_reply_after_peer_close_fails_quietly);
	g_test_add_func("/ctrlproto/write-all-warns-on-real-failure",
			test_write_all_warns_on_real_failure);
	register_ctrlproto_wire_tests();
	register_ctrlproto_v2_tests();
	register_ctrlproto_v2_client_tests();
	register_ctrlproto_v2_stash_tests();
	return g_test_run();
}
