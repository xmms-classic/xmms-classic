#include <errno.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../libxmms/ctrlproto.h"

static void v2_open_pair(int sv[2])
{
	gint rc = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);

	g_assert_cmpint(rc, ==, 0);
}

static void v2_close_pair(int sv[2])
{
	close(sv[0]);
	close(sv[1]);
}

static gsize v2_read_exact(int fd, void *buf, size_t length)
{
	gsize done = 0;
	ssize_t got;

	while (done < length)
	{
		got = read(fd, (char *) buf + done, length - done);
		if (got <= 0)
			break;
		done += (gsize) got;
	}
	return done;
}

static void test_v2_layout_is_frozen(void)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0x1234, 0x89abcdef,
		CMD_PING, 0x01020304
	};
	const guint8 expected[XMMS_CTRL_V2_HEADER_SIZE] = {
		'X', 'M', '2', 'F', 2, 1, 0x34, 0x12,
		0xef, 0xcd, 0xab, 0x89, 0x1f, 0x00, 0x00, 0x00,
		0x04, 0x03, 0x02, 0x01
	};
	guint8 bytes[XMMS_CTRL_V2_HEADER_SIZE];
	XmmsCtrlV2FrameHeader decoded;

	g_assert_cmpuint(offsetof(XmmsCtrlV2FrameHeader, version), ==, 0);
	g_assert_cmpuint(XMMS_CTRL_V2_HEADER_SIZE, ==, 20);
	g_assert_cmpuint(XMMS_CTRL_V2_HELLO_REQUEST_SIZE, ==, 12);
	g_assert_cmpuint(XMMS_CTRL_V2_HELLO_REPLY_SIZE, ==, 32);
	g_assert_cmpuint(XMMS_CTRL_V2_PROBE_SIZE, ==, 16);
	g_assert_cmpuint(XMMS_CTRL_INSTANCE_ID_SIZE, ==, 16);
	g_assert_cmpuint(XMMS_CTRL_V2_MAX_PAYLOAD, ==, XMMS_CTRL_MAX_PAYLOAD);
	g_assert_cmpuint(XMMS_CTRL_V2_CAP_PING, ==, 1);
	g_assert_cmpuint(XMMS_CTRL_V2_FLAG_REJECTED, ==, 1);
	g_assert_cmpint(CMD_V2_HELLO, ==, 73);

	xmms_ctrl_v2_header_encode(&header, bytes);
	g_assert_cmpmem(bytes, sizeof (bytes), expected, sizeof (expected));
	g_assert_true(xmms_ctrl_v2_header_decode(bytes, &decoded));
	g_assert_cmpuint(decoded.version, ==, header.version);
	g_assert_cmpuint(decoded.type, ==, header.type);
	g_assert_cmpuint(decoded.flags, ==, header.flags);
	g_assert_cmpuint(decoded.request_id, ==, header.request_id);
	g_assert_cmpuint(decoded.command, ==, header.command);
	g_assert_cmpuint(decoded.length, ==, header.length);
	bytes[0] = 'Y';
	g_assert_false(xmms_ctrl_v2_header_decode(bytes, &decoded));
}

static void test_v2_hello_wire(void)
{
	XmmsCtrlV2HelloRequest request = {
		2, 2, XMMS_CTRL_V2_CAP_PING, 0
	};
	const guint8 expected_request[12] = {
		2, 0, 2, 0, 1, 0, 0, 0, 0, 0, 0, 0
	};
	XmmsCtrlV2HelloRequest decoded_request;
	XmmsCtrlV2HelloReply reply = { 0 };
	XmmsCtrlV2HelloReply decoded_reply;
	guint8 reply_bytes[XMMS_CTRL_V2_HELLO_REPLY_SIZE];
	guint8 probe[XMMS_CTRL_V2_PROBE_SIZE];
	guint8 request_bytes[XMMS_CTRL_V2_HELLO_REQUEST_SIZE];
	guint8 i;

	xmms_ctrl_v2_hello_request_encode(&request, request_bytes);
	g_assert_cmpmem(request_bytes, sizeof (request_bytes),
			expected_request, sizeof (expected_request));
	g_assert_true(xmms_ctrl_v2_hello_request_decode(request_bytes,
						sizeof (request_bytes),
						&decoded_request));
	g_assert_cmpuint(decoded_request.min_version, ==, 2);
	g_assert_cmpuint(decoded_request.max_version, ==, 2);
	g_assert_cmpuint(decoded_request.capabilities, ==,
			 XMMS_CTRL_V2_CAP_PING);
	g_assert_false(xmms_ctrl_v2_hello_request_decode(request_bytes, 11,
							 &decoded_request));

	reply.version = 2;
	reply.status = XMMS_CTRL_V2_HELLO_OK;
	reply.capabilities = XMMS_CTRL_V2_CAP_PING;
	reply.max_payload = XMMS_CTRL_V2_MAX_PAYLOAD;
	for (i = 0; i < XMMS_CTRL_INSTANCE_ID_SIZE; i++)
		reply.instance_id[i] = i + 1;
	xmms_ctrl_v2_hello_reply_encode(&reply, reply_bytes);
	g_assert_cmpuint(reply_bytes[0], ==, 2);
	g_assert_cmpuint(reply_bytes[1], ==, 0);
	g_assert_cmpuint(reply_bytes[2], ==, 0);
	g_assert_cmpuint(reply_bytes[3], ==, 0);
	g_assert_cmpuint(reply_bytes[4], ==, 1);
	g_assert_cmpuint(reply_bytes[5], ==, 0);
	g_assert_cmpuint(reply_bytes[6], ==, 0);
	g_assert_cmpuint(reply_bytes[7], ==, 0);
	g_assert_cmpuint(reply_bytes[8], ==,
			 (guint8) (XMMS_CTRL_V2_MAX_PAYLOAD & 0xff));
	g_assert_cmpuint(reply_bytes[9], ==,
			 (guint8) ((XMMS_CTRL_V2_MAX_PAYLOAD >> 8) & 0xff));
	g_assert_cmpuint(reply_bytes[10], ==,
			 (guint8) ((XMMS_CTRL_V2_MAX_PAYLOAD >> 16) & 0xff));
	g_assert_cmpuint(reply_bytes[11], ==,
			 (guint8) ((XMMS_CTRL_V2_MAX_PAYLOAD >> 24) & 0xff));
	g_assert_cmpmem(reply_bytes + 16, XMMS_CTRL_INSTANCE_ID_SIZE,
			reply.instance_id, XMMS_CTRL_INSTANCE_ID_SIZE);
	g_assert_true(xmms_ctrl_v2_hello_reply_decode(reply_bytes,
						sizeof (reply_bytes), &decoded_reply));
	g_assert_cmpuint(decoded_reply.version, ==, 2);
	g_assert_cmpuint(decoded_reply.status, ==,
			 XMMS_CTRL_V2_HELLO_OK);
	g_assert_cmpuint(decoded_reply.capabilities, ==,
			 XMMS_CTRL_V2_CAP_PING);
	g_assert_cmpuint(decoded_reply.max_payload, ==,
			 XMMS_CTRL_V2_MAX_PAYLOAD);
	g_assert_cmpmem(decoded_reply.instance_id,
			XMMS_CTRL_INSTANCE_ID_SIZE, reply.instance_id,
			XMMS_CTRL_INSTANCE_ID_SIZE);
	g_assert_false(xmms_ctrl_v2_hello_reply_decode(reply_bytes, 31,
						       &decoded_reply));

	xmms_ctrl_v2_probe_encode(&request, probe);
	g_assert_cmpmem(probe, 4, "XM2H", 4);
	g_assert_cmpmem(probe + 4, 12, request_bytes, 12);
	g_assert_true(xmms_ctrl_v2_probe_is_hello(probe, sizeof (probe)));
	g_assert_true(xmms_ctrl_v2_probe_decode(probe, sizeof (probe),
						&decoded_request));
	g_assert_cmpuint(decoded_request.max_version, ==, 2);
	g_assert_false(xmms_ctrl_v2_probe_is_hello(probe, 4));
	probe[3] = 'X';
	g_assert_false(xmms_ctrl_v2_probe_is_hello(probe, sizeof (probe)));
}

static void test_v2_negotiation(void)
{
	XmmsCtrlV2HelloRequest request = {
		2, 2, XMMS_CTRL_V2_CAP_PING | 0x80000000u, 0
	};
	XmmsCtrlV2HelloReply reply = { 0 };
	guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE];
	guint8 i;

	for (i = 0; i < XMMS_CTRL_INSTANCE_ID_SIZE; i++)
		instance_id[i] = (guint8) (0xa0 + i);
	g_assert_true(xmms_ctrl_v2_negotiate(&request,
					     XMMS_CTRL_V2_CAP_PING,
					     instance_id, &reply));
	g_assert_cmpuint(reply.version, ==, 2);
	g_assert_cmpuint(reply.status, ==, XMMS_CTRL_V2_HELLO_OK);
	g_assert_cmpuint(reply.capabilities, ==, XMMS_CTRL_V2_CAP_PING);
	g_assert_cmpuint(reply.max_payload, ==, XMMS_CTRL_V2_MAX_PAYLOAD);
	g_assert_cmpmem(reply.instance_id, XMMS_CTRL_INSTANCE_ID_SIZE,
			instance_id, XMMS_CTRL_INSTANCE_ID_SIZE);

	request.min_version = 1;
	request.max_version = 2;
	g_assert_true(xmms_ctrl_v2_negotiate(&request,
					     XMMS_CTRL_V2_CAP_PING,
					     instance_id, &reply));
	g_assert_cmpuint(reply.version, ==, 2);

	request.min_version = 3;
	request.max_version = 4;
	g_assert_false(xmms_ctrl_v2_negotiate(&request,
					      XMMS_CTRL_V2_CAP_PING,
					      instance_id, &reply));
	g_assert_cmpuint(reply.version, ==, 0);
	g_assert_cmpuint(reply.status, ==,
			 XMMS_CTRL_V2_HELLO_UNSUPPORTED_VERSION);
	g_assert_cmpuint(reply.capabilities, ==, 0);

	request.min_version = 0;
	request.max_version = 1;
	g_assert_false(xmms_ctrl_v2_negotiate(&request,
					      XMMS_CTRL_V2_CAP_PING,
					      instance_id, &reply));
	request.min_version = 4;
	request.max_version = 2;
	g_assert_false(xmms_ctrl_v2_negotiate(&request,
					      XMMS_CTRL_V2_CAP_PING,
					      instance_id, &reply));
	request.min_version = 2;
	request.max_version = 2;
	request.capabilities = 0;
	g_assert_true(xmms_ctrl_v2_negotiate(&request,
					     XMMS_CTRL_V2_CAP_PING,
					     instance_id, &reply));
	g_assert_cmpuint(reply.capabilities, ==, 0);
}

static void test_v2_instance_ids_are_fresh(void)
{
	guint8 first[XMMS_CTRL_INSTANCE_ID_SIZE];
	guint8 second[XMMS_CTRL_INSTANCE_ID_SIZE];
	guint8 zero[XMMS_CTRL_INSTANCE_ID_SIZE] = { 0 };

	xmms_ctrl_v2_generate_instance_id(first);
	xmms_ctrl_v2_generate_instance_id(second);
	g_assert_true(memcmp(first, zero, sizeof (first)) != 0);
	g_assert_true(memcmp(first, second, sizeof (first)) != 0);
}

static void test_v2_reader_truncated_header(void)
{
	const guint8 magic[4] = { 'X', 'M', '2', 'F' };
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader hdr;
	gpointer data = (gpointer) 0x1;
	XmmsCtrlReadResult result;
	ssize_t written;
	int sv[2];

	v2_open_pair(sv);
	xmms_ctrl_v2_reader_init(&reader);
	written = write(sv[0], magic, sizeof (magic));
	g_assert_cmpint(written, ==, sizeof (magic));
	result = xmms_ctrl_v2_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_INCOMPLETE);
	g_assert_null(data);
	g_assert_true(xmms_ctrl_v2_reader_has_partial(&reader));
	xmms_ctrl_v2_reader_clear(&reader);
	v2_close_pair(sv);
}

static void test_v2_reader_truncated_payload(void)
{
	XmmsCtrlV2FrameHeader sent = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0, 7, CMD_PING, 4
	};
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader hdr;
	gpointer data = (gpointer) 0x1;
	XmmsCtrlReadResult result;
	guint8 header[XMMS_CTRL_V2_HEADER_SIZE];
	ssize_t written;
	int sv[2];

	v2_open_pair(sv);
	xmms_ctrl_v2_reader_init(&reader);
	xmms_ctrl_v2_header_encode(&sent, header);
	written = write(sv[0], header, sizeof (header));
	g_assert_cmpint(written, ==, sizeof (header));
	written = write(sv[0], "ab", 2);
	g_assert_cmpint(written, ==, 2);
	result = xmms_ctrl_v2_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_INCOMPLETE);
	g_assert_null(data);
	written = write(sv[0], "cd", 2);
	g_assert_cmpint(written, ==, 2);
	result = xmms_ctrl_v2_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_COMPLETE);
	g_assert_cmpuint(hdr.request_id, ==, 7);
	g_assert_cmpuint(hdr.command, ==, CMD_PING);
	g_assert_nonnull(data);
	g_assert_cmpmem(data, 4, "abcd", 4);
	g_assert_false(xmms_ctrl_v2_reader_has_partial(&reader));
	g_free(data);
	xmms_ctrl_v2_reader_clear(&reader);
	v2_close_pair(sv);
}

typedef enum
{
	REJECT_MAGIC,
	REJECT_VERSION,
	REJECT_TYPE
}
RejectField;

static void reject_v2_header(RejectField field)
{
	XmmsCtrlV2FrameHeader bad = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0, 1, CMD_PING, 0
	};
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader hdr;
	gpointer data = (gpointer) 0x1;
	XmmsCtrlReadResult result;
	guint8 header[XMMS_CTRL_V2_HEADER_SIZE];
	ssize_t written;
	int sv[2];

	v2_open_pair(sv);
	xmms_ctrl_v2_reader_init(&reader);
	if (field == REJECT_VERSION)
		bad.version = 3;
	if (field == REJECT_TYPE)
		bad.type = XMMS_CTRL_V2_FRAME_EVENT + 1;
	xmms_ctrl_v2_header_encode(&bad, header);
	if (field == REJECT_MAGIC)
		header[0] = 'Y';
	written = write(sv[0], header, sizeof (header));
	g_assert_cmpint(written, ==, sizeof (header));
	result = xmms_ctrl_v2_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_ERROR);
	g_assert_null(data);
	xmms_ctrl_v2_reader_clear(&reader);
	v2_close_pair(sv);
}

static void test_v2_reader_rejects_bad_magic(void)
{
	reject_v2_header(REJECT_MAGIC);
}

static void test_v2_reader_rejects_unsupported_version(void)
{
	reject_v2_header(REJECT_VERSION);
}

static void test_v2_reader_rejects_wrong_type(void)
{
	reject_v2_header(REJECT_TYPE);
}

static void test_v2_reader_rejects_oversized_payload(void)
{
	XmmsCtrlV2FrameHeader bad = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0, 1, CMD_PING,
		XMMS_CTRL_V2_MAX_PAYLOAD + 1
	};
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader hdr;
	gpointer data = (gpointer) 0x1;
	XmmsCtrlReadResult result;
	guint8 header[XMMS_CTRL_V2_HEADER_SIZE];
	ssize_t written;
	int sv[2];

	v2_open_pair(sv);
	xmms_ctrl_v2_reader_init(&reader);
	xmms_ctrl_v2_header_encode(&bad, header);
	written = write(sv[0], header, sizeof (header));
	g_assert_cmpint(written, ==, sizeof (header));
	result = xmms_ctrl_v2_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_ERROR);
	g_assert_null(data);
	xmms_ctrl_v2_reader_clear(&reader);
	v2_close_pair(sv);
}

static void test_v2_frame_round_trip(void)
{
	XmmsCtrlV2FrameHeader sent = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0, 0x11223344u, CMD_PING, 5
	};
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader hdr;
	GByteArray *frame = NULL;
	gpointer data = (gpointer) 0x1;
	XmmsCtrlReadResult result;
	int sv[2];

	v2_open_pair(sv);
	g_assert_true(xmms_ctrl_v2_frame_encode(&sent, "hello", 5, &frame));
	g_assert_nonnull(frame);
	g_assert_cmpuint(frame->len, ==,
			 XMMS_CTRL_V2_HEADER_SIZE + 5);
	{
		ssize_t written = write(sv[0], frame->data, frame->len);

		g_assert_cmpint(written, ==, (ssize_t) frame->len);
	}
	g_byte_array_free(frame, TRUE);
	xmms_ctrl_v2_reader_init(&reader);
	result = xmms_ctrl_v2_reader_read(&reader, sv[1], &hdr, &data);
	g_assert_cmpint(result, ==, XMMS_CTRL_READ_COMPLETE);
	g_assert_cmpuint(hdr.request_id, ==, 0x11223344u);
	g_assert_cmpuint(hdr.command, ==, CMD_PING);
	g_assert_cmpuint(hdr.length, ==, 5);
	g_assert_cmpmem(data, 5, "hello", 5);
	g_free(data);
	xmms_ctrl_v2_reader_clear(&reader);
	frame = NULL;
	g_assert_false(xmms_ctrl_v2_frame_encode(&sent, NULL,
						 XMMS_CTRL_V2_MAX_PAYLOAD + 1,
						 &frame));
	g_assert_null(frame);
	v2_close_pair(sv);
}

static void test_v2_ping_reply_round_trip(void)
{
	XmmsCtrlV2FrameHeader reply = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REPLY, 0, 0x5a5a, CMD_PING, 0
	};
	guint8 header[XMMS_CTRL_V2_HEADER_SIZE];
	XmmsCtrlV2FrameHeader request;
	gpointer data = (gpointer) 0x1;
	guint32 length = 99;
	gint sv[2];

	v2_open_pair(sv);
	g_assert_true(xmms_ctrl_v2_send_ping(sv[0], 0x5a5a));
	g_assert_cmpuint(v2_read_exact(sv[1], header, sizeof (header)), ==,
			 sizeof (header));
	g_assert_true(xmms_ctrl_v2_header_decode(header, &request));
	g_assert_cmpuint(request.version, ==, XMMS_CTRL_PROTOCOL_VERSION_V2);
	g_assert_cmpuint(request.type, ==, XMMS_CTRL_V2_FRAME_REQUEST);
	g_assert_cmpuint(request.request_id, ==, 0x5a5a);
	g_assert_cmpuint(request.command, ==, CMD_PING);
	g_assert_cmpuint(request.length, ==, 0);

	xmms_ctrl_v2_header_encode(&reply, header);
	{
		ssize_t written = write(sv[1], header, sizeof (header));

		g_assert_cmpint(written, ==, (ssize_t) sizeof (header));
	}
	g_assert_true(xmms_ctrl_v2_recv_reply_timeout(sv[0], 0x5a5a,
						      CMD_PING, &data,
						      &length, 1000));
	g_assert_null(data);
	g_assert_cmpuint(length, ==, 0);
	v2_close_pair(sv);
}

static void test_v2_reply_truncated(void)
{
	XmmsCtrlV2FrameHeader reply = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REPLY, 0, 9, CMD_PING, 8
	};
	guint8 header[XMMS_CTRL_V2_HEADER_SIZE];
	gpointer data = (gpointer) 0x1;
	guint32 length = 0;
	ssize_t written;
	int sv[2];

	v2_open_pair(sv);
	xmms_ctrl_v2_header_encode(&reply, header);
	written = write(sv[1], header, sizeof (header));
	g_assert_cmpint(written, ==, sizeof (header));
	written = write(sv[1], "abc", 3);
	g_assert_cmpint(written, ==, 3);
	shutdown(sv[1], SHUT_WR);
	g_assert_false(xmms_ctrl_v2_recv_reply_timeout(sv[0], 9, CMD_PING,
						       &data, &length, 1000));
	g_assert_null(data);
	v2_close_pair(sv);
}

void register_ctrlproto_v2_subscription_tests(void);
void register_ctrlproto_v2_tests(void);
void register_ctrlproto_v2_tests(void)
{
	register_ctrlproto_v2_subscription_tests();
	g_test_add_func("/ctrlproto/v2-layout-is-frozen",
			test_v2_layout_is_frozen);
	g_test_add_func("/ctrlproto/v2-hello-wire", test_v2_hello_wire);
	g_test_add_func("/ctrlproto/v2-negotiation", test_v2_negotiation);
	g_test_add_func("/ctrlproto/v2-instance-ids-are-fresh",
			test_v2_instance_ids_are_fresh);
	g_test_add_func("/ctrlproto/v2-reader-truncated-header",
			test_v2_reader_truncated_header);
	g_test_add_func("/ctrlproto/v2-reader-truncated-payload",
			test_v2_reader_truncated_payload);
	g_test_add_func("/ctrlproto/v2-reader-rejects-bad-magic",
			test_v2_reader_rejects_bad_magic);
	g_test_add_func("/ctrlproto/v2-reader-rejects-unsupported-version",
			test_v2_reader_rejects_unsupported_version);
	g_test_add_func("/ctrlproto/v2-reader-rejects-wrong-type",
			test_v2_reader_rejects_wrong_type);
	g_test_add_func("/ctrlproto/v2-reader-rejects-oversized-payload",
			test_v2_reader_rejects_oversized_payload);
	g_test_add_func("/ctrlproto/v2-frame-round-trip",
			test_v2_frame_round_trip);
	g_test_add_func("/ctrlproto/v2-ping-reply-round-trip",
			test_v2_ping_reply_round_trip);
	g_test_add_func("/ctrlproto/v2-reply-truncated",
			test_v2_reply_truncated);
}
