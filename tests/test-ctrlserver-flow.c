#include <fcntl.h>
#include "test-ctrlserver-support.h"
#include "test-ctrlserver-reactor.h"

static void add_fake_plugin(FakeBackend *fake, guint16 index, gsize length)
{
	gchar *description = g_malloc0(length + 1);

	memset(description, 'a' + (index % 26), length);
	g_ptr_array_add(fake->plugins,
			xmms_ctrl_plugin_info_new(index, XMMS_CTRL_PLUGIN_VIS,
						  0, "vis.so", description));
	g_free(description);
}

static gboolean wait_outbox_pending(CtrlReaderThread *state,
				    gboolean pending, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	for (;;)
	{
		gboolean now = xmms_ctrl_outbox_pending_count(xmms_ctrl_reactor_outbox(state->reactor)) > 0;

		if (now == pending)
			return TRUE;
		if (g_get_monotonic_time() >= deadline)
			return FALSE;
		g_usleep(10000);
	}
}

static void check_healthy_ping(CtrlReaderThread *state,
			       const struct sockaddr_un *address)
{
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fd = ctrl_test_connect(address);

	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_PING, NULL, 0);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	{
		gint pings = g_atomic_int_get(&state->pings);

		g_assert_cmpint(pings, ==, 1);
	}
	close(fd);
}

static void test_slow_reader_does_not_block_healthy_ping(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	XmmsCtrlCategoryRequest request = { XMMS_CTRL_PLUGIN_VIS, 0 };
	CtrlReaderThread state;
	struct sockaddr_un address;
	GThread *thread;
	XmmsCtrlOutbox *outbox;
	gint slow_fd;
	guint i;

	fake.plugins = g_ptr_array_new_with_free_func(xmms_ctrl_plugin_info_free);
	for (i = 0; i < 8; i++)
		add_fake_plugin(&fake, (guint16) i, 8000);
	thread = ctrl_test_reader_start(&state, registry, fake_backend(&fake),
					5000, 20, 4096, &address);
	outbox = xmms_ctrl_reactor_outbox(state.reactor);
	slow_fd = ctrl_test_connect(&address);
	send_request(slow_fd, CMD_PLUGIN_LIST, &request, sizeof (request));
	g_assert_true(wait_outbox_pending(&state, TRUE, 2000));
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), >, 0);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), <=,
			 XMMS_CTRL_MAX_PENDING_BYTES);

	g_atomic_int_set(&state.pings, 0);
	check_healthy_ping(&state, &address);

	ctrl_test_set_recv_timeout(slow_fd, 2000);
	{
		ServerPktHeader slow_hdr;
		gpointer slow_reply = NULL;
		guint32 count;

		recv_reply(slow_fd, &slow_hdr, &slow_reply);
		memcpy(&count, slow_reply, sizeof (count));
		g_assert_cmpuint(count, ==, 8);
		g_assert_cmpuint(slow_hdr.data_length, ==,
				 4 + 8 * (8 + 8001));
		g_free(slow_reply);
	}
	g_assert_true(wait_outbox_pending(&state, FALSE, 2000));
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 0);
	close(slow_fd);
	g_atomic_int_set(&state.pings, 0);
	check_healthy_ping(&state, &address);

	ctrl_test_reader_stop(&state, &address, thread);
	xmms_ctrl_registry_free(registry);
	g_ptr_array_unref(fake.plugins);
}

static void test_slow_reader_over_bound_is_disconnected(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	XmmsCtrlCategoryRequest request = { XMMS_CTRL_PLUGIN_VIS, 0 };
	CtrlReaderThread state;
	struct sockaddr_un address;
	GThread *thread;
	XmmsCtrlOutbox *outbox;
	gint slow_fd;
	guint i;

	fake.plugins = g_ptr_array_new_with_free_func(xmms_ctrl_plugin_info_free);
	for (i = 0; i < 6; i++)
		add_fake_plugin(&fake, (guint16) i, 50000);
	thread = ctrl_test_reader_start(&state, registry, fake_backend(&fake),
					5000, 20, 0, &address);
	outbox = xmms_ctrl_reactor_outbox(state.reactor);
	slow_fd = ctrl_test_connect(&address);
	send_request(slow_fd, CMD_PLUGIN_LIST, &request, sizeof (request));
	g_assert_true(ctrl_test_wait_for_peer_close(slow_fd, 2000));
	g_assert_cmpuint(xmms_ctrl_outbox_pending_count(outbox), ==, 0);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 0);
	close(slow_fd);
	g_atomic_int_set(&state.pings, 0);
	check_healthy_ping(&state, &address);

	ctrl_test_reader_stop(&state, &address, thread);
	xmms_ctrl_registry_free(registry);
	g_ptr_array_unref(fake.plugins);
}

static void test_reply_ack_order_and_single_extended_reply(void)
{
	const gchar request[] = "xmms\0output_plugin";
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	CtrlReaderThread state;
	struct sockaddr_un address;
	GThread *thread;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint value;
	gchar byte;
	gssize got;
	gint fd;

	fake.stored_value = g_strdup("libALSA.so");
	backend = fake_backend(&fake);
	thread = ctrl_test_reader_start(&state, registry, backend, 5000, 20,
					0, &address);

	fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_GET_VERSION, NULL, 0);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (value));
	memcpy(&value, reply, sizeof (value));
	g_assert_cmpint(value, ==, 0x09a3);
	g_free(reply);
	reply = NULL;
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	got = recv(fd, &byte, 1, MSG_DONTWAIT);
	g_assert_cmpint(got, ==, 0);
	close(fd);

	fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_CONFIG_GET, request, sizeof (request));
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==,
			 sizeof (XmmsCtrlConfigReply) + strlen("libALSA.so") + 1);
	{
		XmmsCtrlConfigReply config;

		memcpy(&config, reply, sizeof (config));
		g_assert_cmpuint(config.found, ==, 1);
		g_assert_cmpstr((gchar *) reply + sizeof (config), ==,
				"libALSA.so");
	}
	g_free(reply);
	reply = NULL;
	got = recv(fd, &byte, 1, MSG_DONTWAIT);
	g_assert_cmpint(got, ==, 0);
	close(fd);

	ctrl_test_reader_stop(&state, &address, thread);
	xmms_ctrl_registry_free(registry);
	g_free(fake.stored_value);
}

static void test_outbox_bounds_and_disconnect(void)
{
	const gchar payload[] = "0123456789012345678901234567890123456789";
	XmmsCtrlOutbox *outbox;
	struct pollfd pfd;
	int sv[2];
	guint ready;

	open_pair(sv);
	outbox = xmms_ctrl_outbox_new_with_limits(32, 32);
	g_assert_false(xmms_ctrl_outbox_queue_reply(outbox, sv[1], payload, 40,
						    FALSE, FALSE));
	{
		gint flags = fcntl(sv[1], F_GETFD);

		g_assert_cmpint(flags, ==, -1);
	}
	close(sv[0]);
	xmms_ctrl_outbox_free(outbox);

	open_pair(sv);
	outbox = xmms_ctrl_outbox_new_with_limits(32, 32);
	g_assert_false(xmms_ctrl_outbox_queue_reply(outbox, sv[1], payload, 40,
						    FALSE, TRUE));
	{
		gint flags = fcntl(sv[1], F_GETFD);

		g_assert_cmpint(flags, >=, 0);
	}
	close_pair(sv);
	xmms_ctrl_outbox_free(outbox);

	open_pair(sv);
	outbox = xmms_ctrl_outbox_new();
	g_assert_true(xmms_ctrl_outbox_queue_reply(outbox, sv[1], "ok", 2,
						   FALSE, FALSE));
	close(sv[0]);
	ready = xmms_ctrl_outbox_prepare_poll(outbox, &pfd, 0, 1);
	g_assert_cmpuint(ready, ==, 1);
	{
		gint polled = poll(&pfd, 1, 100);

		g_assert_cmpint(polled, >, 0);
	}
	g_assert_true(xmms_ctrl_outbox_process_poll(outbox, &pfd, 1) > 0);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_count(outbox), ==, 0);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 0);
	{
		gint flags = fcntl(sv[1], F_GETFD);

		g_assert_cmpint(flags, ==, -1);
	}
	xmms_ctrl_outbox_free(outbox);
}

static void test_slow_reader_flush_deadline(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	XmmsCtrlCategoryRequest request = { XMMS_CTRL_PLUGIN_VIS, 0 };
	CtrlReaderThread state;
	struct sockaddr_un address;
	GThread *thread;
	XmmsCtrlOutbox *outbox;
	gint slow_fd;
	guint i;

	fake.plugins = g_ptr_array_new_with_free_func(xmms_ctrl_plugin_info_free);
	for (i = 0; i < 8; i++)
		add_fake_plugin(&fake, (guint16) i, 8000);
	thread = ctrl_test_reader_start_with_timeout(&state, registry,
						     fake_backend(&fake), 5000,
						     20, 4096, 0, &address);
	outbox = xmms_ctrl_reactor_outbox(state.reactor);
	slow_fd = ctrl_test_connect(&address);
	send_request(slow_fd, CMD_PLUGIN_LIST, &request, sizeof (request));
	g_assert_true(ctrl_test_wait_for_peer_close(slow_fd, 2000));
	g_assert_cmpuint(xmms_ctrl_outbox_pending_count(outbox), ==, 0);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 0);
	close(slow_fd);
	ctrl_test_reader_stop(&state, &address, thread);
	xmms_ctrl_registry_free(registry);
	g_ptr_array_unref(fake.plugins);
}

static void test_outbox_deadline_expires_pending(void)
{
	gchar *payload = g_malloc0(60000);
	XmmsCtrlOutbox *outbox;
	gint flags;
	gint sv[2];

	memset(payload, 0x33, 60000);
	open_pair(sv);
	outbox = xmms_ctrl_outbox_new_with_timeout(65536, 65536, 60000);
	g_assert_true(xmms_ctrl_outbox_queue_reply(outbox, sv[1], payload, 60000, FALSE, FALSE));
	g_assert_cmpint(xmms_ctrl_outbox_expire(outbox), ==, 0);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_count(outbox), ==, 1);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), >, 0);
	close(sv[0]);
	xmms_ctrl_outbox_free(outbox);

	open_pair(sv);
	outbox = xmms_ctrl_outbox_new_with_timeout(65536, 65536, 0);
	g_assert_true(xmms_ctrl_outbox_queue_reply(outbox, sv[1], payload, 60000, FALSE, FALSE));
	g_assert_cmpuint(xmms_ctrl_outbox_pending_count(outbox), ==, 1);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), >, 0);
	g_assert_cmpint(xmms_ctrl_outbox_expire(outbox), ==, 1);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_count(outbox), ==, 0);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 0);
	flags = fcntl(sv[1], F_GETFD);
	g_assert_cmpint(flags, ==, -1);
	close(sv[0]);
	xmms_ctrl_outbox_free(outbox);
	g_free(payload);
}

static void test_outbox_broken_accounting(void)
{
	XmmsCtrlOutbox *outbox;
	gint flags;
	gint sv[2];

	open_pair(sv);
	outbox = xmms_ctrl_outbox_new_with_limits(32, 32);
	g_assert_true(xmms_ctrl_outbox_queue_reply(outbox, sv[1], "0123456789", 10, FALSE, FALSE));
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 18);
	g_assert_false(xmms_ctrl_outbox_queue_reply(outbox, sv[1], "0123456789", 10, FALSE, FALSE));
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 0);
	g_assert_false(xmms_ctrl_outbox_queue_reply(outbox, sv[1], "x", 1, FALSE, FALSE));
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 0);
	g_assert_cmpint(xmms_ctrl_outbox_expire(outbox), ==, 1);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_count(outbox), ==, 0);
	g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 0);
	flags = fcntl(sv[1], F_GETFD);
	g_assert_cmpint(flags, ==, -1);
	close(sv[0]);
	xmms_ctrl_outbox_free(outbox);
}

typedef struct
{
	XmmsCtrlOutbox *outbox;
	volatile gint stop;
} FlushThread;

static gpointer flush_thread_main(gpointer data)
{
	FlushThread *state = data;

	while (!g_atomic_int_get(&state->stop))
	{
		struct pollfd pfd;
		guint ready = xmms_ctrl_outbox_prepare_poll(state->outbox, &pfd, 0, 1);

		if (ready)
		{
			pfd.revents = POLLOUT;
			xmms_ctrl_outbox_process_poll(state->outbox, &pfd, 1);
		}
		else
			g_usleep(50);
	}
	return NULL;
}

static void test_outbox_concurrent_flush_and_overflow(void)
{
	gchar *payload = g_malloc0(120000);
	guint iteration;

	memset(payload, 0x5a, 120000);
	for (iteration = 0; iteration < 100; iteration++)
	{
		XmmsCtrlOutbox *outbox =
			xmms_ctrl_outbox_new_with_limits(131072, 131072);
		FlushThread flush = { outbox, 0 };
		GThread *thread;
		gint small = 4096;
		gint rc;
		gint sv[2];
		gboolean overflowed = FALSE;
		guint attempt;
		gint64 deadline;

		open_pair(sv);
		rc = setsockopt(sv[1], SOL_SOCKET, SO_SNDBUF, &small, sizeof (small));
		g_assert_cmpint(rc, ==, 0);
		thread = g_thread_new("ctrl-flush", flush_thread_main, &flush);
		g_assert_true(xmms_ctrl_outbox_queue_reply(outbox, sv[1], payload, 120000, FALSE, FALSE));
		g_thread_yield();
		for (attempt = 0; attempt < 1000 && !overflowed; attempt++)
		{
			if (!xmms_ctrl_outbox_queue_reply(outbox, sv[1], payload, 120000, FALSE, FALSE))
				overflowed = TRUE;
		}
		g_assert_true(overflowed);
		deadline = g_get_monotonic_time() + 2000000;
		while (xmms_ctrl_outbox_pending_count(outbox) != 0 &&
		       g_get_monotonic_time() < deadline)
			g_usleep(1000);
		g_assert_cmpuint(xmms_ctrl_outbox_pending_count(outbox), ==, 0);
		g_assert_cmpuint(xmms_ctrl_outbox_pending_bytes(outbox), ==, 0);
		g_atomic_int_set(&flush.stop, 1);
		g_thread_join(thread);
		close(sv[0]);
		xmms_ctrl_outbox_free(outbox);
	}
	g_free(payload);
}

void register_ctrlserver_flow_tests(void)
{
	g_test_add_func("/ctrlserver/slow-reader-healthy-ping",
			test_slow_reader_does_not_block_healthy_ping);
	g_test_add_func("/ctrlserver/slow-reader-over-bound",
			test_slow_reader_over_bound_is_disconnected);
	g_test_add_func("/ctrlserver/reply-ack-order",
			test_reply_ack_order_and_single_extended_reply);
	g_test_add_func("/ctrlserver/outbox-bounds-disconnect",
			test_outbox_bounds_and_disconnect);
	g_test_add_func("/ctrlserver/outbox-concurrent-flush",
			test_outbox_concurrent_flush_and_overflow);
	g_test_add_func("/ctrlserver/slow-reader-deadline",
			test_slow_reader_flush_deadline);
	g_test_add_func("/ctrlserver/outbox-deadline-expires",
			test_outbox_deadline_expires_pending);
	g_test_add_func("/ctrlserver/outbox-broken-accounting",
			test_outbox_broken_accounting);
}
