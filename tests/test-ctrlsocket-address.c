#include <errno.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <poll.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "../libxmms/xmmsctrl.h"
#include "../libxmms/xmmsctrl_internal.h"
#include "../xmms/control_reactor.h"
#include "../xmms/control_server.h"

static gint test_session(void)
{
	return 30000 + (gint) (getpid() % 10000);
}

static void use_filesystem_mode(void)
{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
}

static void use_abstract_mode(const gchar *instance)
{
	g_setenv("XMMS_SOCKET_ABSTRACT", "1", TRUE);
	if (instance)
		g_setenv("SNAP_INSTANCE_NAME", instance, TRUE);
	else
		g_unsetenv("SNAP_INSTANCE_NAME");
}

static gint listen_at_session(gint session, struct sockaddr_un *address)
{
	gint fd;
	gint bound;
	gint listening;
	gsize length;

	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(fd, >=, 0);
	length = xmms_ctrl_socket_address(session, address);
	g_assert_cmpuint(length, >, 0);
	if (!xmms_ctrl_socket_is_abstract())
		g_unlink(address->sun_path);
	bound = bind(fd, (struct sockaddr *) address, length);
	g_assert_cmpint(bound, ==, 0);
	listening = listen(fd, 2);
	g_assert_cmpint(listening, ==, 0);
	return fd;
}

static void round_trip(gint session, struct sockaddr_un *address,
		       gboolean with_timeout)
{
	gint server_fd;
	gint client_fd;
	gint accepted_fd;

	server_fd = listen_at_session(session, address);
	if (with_timeout)
		client_fd = xmms_connect_to_session_timeout(session, 5000);
	else
		client_fd = xmms_connect_to_session(session);
	g_assert_cmpint(client_fd, >=, 0);
	accepted_fd = accept(server_fd, NULL, NULL);
	g_assert_cmpint(accepted_fd, >=, 0);
	close(accepted_fd);
	close(client_fd);
	close(server_fd);
}

static void test_filesystem_address(void)
{
	struct sockaddr_un address;
	gchar *expected;

	use_filesystem_mode();
	g_assert_false(xmms_ctrl_socket_is_abstract());
	g_assert_cmpuint(xmms_ctrl_socket_address(7, &address), ==,
			 sizeof (address));
	expected = g_strdup_printf("%s/xmms_%s.7", g_get_tmp_dir(),
				   g_get_user_name());
	g_assert_cmpstr(address.sun_path, ==, expected);
	g_free(expected);
}

static void test_filesystem_zero_flag(void)
{
	struct sockaddr_un address;

	use_filesystem_mode();
	g_setenv("XMMS_SOCKET_ABSTRACT", "0", TRUE);
	g_assert_false(xmms_ctrl_socket_is_abstract());
	g_assert_cmpuint(xmms_ctrl_socket_address(7, &address), ==,
			 sizeof (address));
	use_filesystem_mode();
}

static void test_abstract_address(void)
{
	struct sockaddr_un address;
	gchar *expected;
	gsize name_length;

	use_abstract_mode("xmms-classic");
	g_assert_true(xmms_ctrl_socket_is_abstract());
	expected = g_strdup_printf("snap.xmms-classic.xmms_%s.7",
				   g_get_user_name());
	name_length = strlen(expected);
	g_assert_cmpuint(xmms_ctrl_socket_address(7, &address), ==,
			 offsetof(struct sockaddr_un, sun_path) + 1 +
			 name_length);
	g_assert_cmpint(address.sun_path[0], ==, '\0');
	g_assert_cmpint(memcmp(address.sun_path + 1, expected,
			       name_length + 1), ==, 0);
	g_free(expected);
	use_filesystem_mode();
}

static void test_abstract_default_instance(void)
{
	struct sockaddr_un address;
	gchar *expected;

	use_abstract_mode(NULL);
	expected = g_strdup_printf("snap.xmms-classic.xmms_%s.7",
				   g_get_user_name());
	g_assert_cmpuint(xmms_ctrl_socket_address(7, &address), >, 0);
	g_assert_cmpstr(address.sun_path + 1, ==, expected);
	g_free(expected);
	use_filesystem_mode();
}

static void test_filesystem_round_trip(void)
{
	struct sockaddr_un address;
	gboolean on_disk;

	use_filesystem_mode();
	round_trip(test_session(), &address, FALSE);
	on_disk = g_file_test(address.sun_path, G_FILE_TEST_EXISTS);
	g_assert_true(on_disk);
	g_unlink(address.sun_path);
}

static void test_abstract_round_trip(void)
{
	struct sockaddr_un address;
	gchar *path;
	gboolean on_disk;

	use_abstract_mode("xmms-classic");
	round_trip(test_session(), &address, TRUE);
	g_assert_cmpint(address.sun_path[0], ==, '\0');
	path = g_strdup_printf("%s/xmms_%s.%d", g_get_tmp_dir(),
			       g_get_user_name(), test_session());
	on_disk = g_file_test(path, G_FILE_TEST_EXISTS);
	g_assert_false(on_disk);
	g_free(path);
	use_filesystem_mode();
}


typedef struct
{
	XmmsCtrlReactor *reactor;
	XmmsCtrlRegistry *registry;
	XmmsCtrlBackend backend;
	gint listen_fd;
	volatile gint stop;
	volatile gint pings;
}
ReaderThreadState;

static void handle_reader_request(gint fd, const ClientPktHeader *hdr,
				  gpointer data, gpointer user_data)
{
	ReaderThreadState *state = user_data;
	XmmsCtrlServeResult result;

	if (hdr->command == CMD_PING)
	{
		g_free(data);
		g_atomic_int_inc(&state->pings);
		xmms_ctrl_send_ack(fd);
		close(fd);
		return;
	}
	if (!xmms_ctrl_server_handles(hdr->command))
	{
		g_free(data);
		close(fd);
		return;
	}
	result = xmms_ctrl_handle_packet(&state->backend, state->registry, fd,
					 hdr->command, data, hdr->data_length);
	g_free(data);
	if (result != XMMS_CTRL_SERVE_KEEP_OPEN)
		close(fd);
}

static gpointer reader_thread_main(gpointer data)
{
	ReaderThreadState *state = data;

	while (!g_atomic_int_get(&state->stop))
		xmms_ctrl_reactor_poll(state->reactor, state->listen_fd, 20,
				       handle_reader_request, state);
	xmms_ctrl_reactor_free(state->reactor);
	state->reactor = NULL;
	return NULL;
}

static void set_recv_timeout(gint fd, gint timeout_ms)
{
	struct timeval tv = { timeout_ms / 1000,
			      (timeout_ms % 1000) * 1000 };
	gint rc;

	rc = setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof (tv));
	g_assert_cmpint(rc, ==, 0);
}

static gboolean wait_for_peer_close(gint fd, gint timeout_ms)
{
	struct pollfd pfd = { fd, POLLIN | POLLHUP, 0 };
	gchar byte;

	for (;;)
	{
		gint ready = poll(&pfd, 1, timeout_ms);
		ssize_t got;

		if (ready < 0)
		{
			if (errno == EINTR)
				continue;
			return FALSE;
		}
		if (ready == 0)
			return FALSE;
		got = recv(fd, &byte, 1, MSG_DONTWAIT);
		if (got == 0)
			return TRUE;
		if (got < 0 && errno != EAGAIN && errno != EWOULDBLOCK &&
		    errno != EINTR)
			return TRUE;
		if (got > 0)
			return FALSE;
	}
}

static void send_partial_request(gint fd)
{
	ClientPktHeader hdr = { XMMS_PROTOCOL_VERSION, CMD_PLAYLIST_ADD, 8 };
	ssize_t written;

	written = write(fd, &hdr, sizeof (hdr));
	g_assert_cmpint(written, ==, sizeof (hdr));
	written = write(fd, "ab", 2);
	g_assert_cmpint(written, ==, 2);
}

static void send_partial_header(gint fd)
{
	ClientPktHeader hdr = { XMMS_PROTOCOL_VERSION, CMD_PLAYLIST_ADD, 8 };
	ssize_t written;

	written = write(fd, &hdr, 3);
	g_assert_cmpint(written, ==, 3);
}

static void check_healthy_ping(gint session, ReaderThreadState *state)
{
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint client_fd;
	gint pings;

	client_fd = xmms_connect_to_session_timeout(session, 5000);
	g_assert_cmpint(client_fd, >=, 0);
	set_recv_timeout(client_fd, 2000);
	g_assert_true(xmms_ctrl_send_request(client_fd, CMD_PING, NULL, 0));
	g_assert_true(xmms_ctrl_recv_reply(client_fd, &hdr, &reply));
	g_assert_null(reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	pings = g_atomic_int_get(&state->pings);
	g_assert_cmpint(pings, ==, 1);
	close(client_fd);
}

static gint register_held_client(gint session, XmmsCtrlRegistry *registry)
{
	const gchar identity[] = "xmms-prefs";
	ServerPktHeader hdr;
	XmmsCtrlStatus status;
	gpointer reply = NULL;
	gint fd;

	fd = xmms_connect_to_session_timeout(session, 5000);
	g_assert_cmpint(fd, >=, 0);
	set_recv_timeout(fd, 2000);
	g_assert_true(xmms_ctrl_send_request(fd, CMD_CLIENT_REGISTER,
					     identity, sizeof (identity)));
	g_assert_true(xmms_ctrl_recv_reply(fd, &hdr, &reply));
	g_assert_nonnull(reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));
	return fd;
}

static void stop_reader(gboolean abstract_mode, gint listen_fd,
			struct sockaddr_un *address, ReaderThreadState *state,
			GThread *thread)
{
	g_atomic_int_set(&state->stop, 1);
	g_thread_join(thread);
	close(listen_fd);
	if (!abstract_mode)
		g_unlink(address->sun_path);
}

static void run_partial_peer_mode(gboolean abstract_mode,
				  gboolean header_only)
{
	struct sockaddr_un address;
	ReaderThreadState state = { 0 };
	GThread *thread;
	gint session, listen_fd, partial_fd, held_fd;

	if (abstract_mode)
		use_abstract_mode("xmms-classic");
	else
		use_filesystem_mode();
	state.registry = xmms_ctrl_registry_new();
	session = test_session();
	listen_fd = listen_at_session(session, &address);
	state.reactor = xmms_ctrl_reactor_new(10000);
	state.listen_fd = listen_fd;
	thread = g_thread_new("ctrl-reader", reader_thread_main, &state);
	held_fd = register_held_client(session, state.registry);
	partial_fd = xmms_connect_to_session_timeout(session, 5000);
	g_assert_cmpint(partial_fd, >=, 0);
	if (header_only)
		send_partial_header(partial_fd);
	else
		send_partial_request(partial_fd);
	check_healthy_ping(session, &state);
	g_assert_true(xmms_ctrl_registry_holds(state.registry, "xmms-prefs"));
	stop_reader(abstract_mode, listen_fd, &address, &state, thread);
	g_assert_true(wait_for_peer_close(partial_fd, 1000));
	g_assert_true(xmms_ctrl_registry_holds(state.registry, "xmms-prefs"));
	close(partial_fd);
	close(held_fd);
	xmms_ctrl_registry_reap(state.registry);
	g_assert_false(xmms_ctrl_registry_holds(state.registry, "xmms-prefs"));

	session = test_session();
	listen_fd = listen_at_session(session, &address);
	partial_fd = xmms_connect_to_session_timeout(session, 5000);
	g_assert_cmpint(partial_fd, >=, 0);
	if (header_only)
		send_partial_header(partial_fd);
	else
		send_partial_request(partial_fd);
	g_atomic_int_set(&state.stop, 0);
	g_atomic_int_set(&state.pings, 0);
	state.reactor = xmms_ctrl_reactor_new(100);
	state.listen_fd = listen_fd;
	thread = g_thread_new("ctrl-reader", reader_thread_main, &state);
	held_fd = register_held_client(session, state.registry);
	g_assert_true(wait_for_peer_close(partial_fd, 2000));
	close(partial_fd);
	check_healthy_ping(session, &state);
	g_assert_true(xmms_ctrl_registry_holds(state.registry, "xmms-prefs"));
	stop_reader(abstract_mode, listen_fd, &address, &state, thread);
	close(held_fd);
	xmms_ctrl_registry_reap(state.registry);
	g_assert_false(xmms_ctrl_registry_holds(state.registry, "xmms-prefs"));
	xmms_ctrl_registry_free(state.registry);
	use_filesystem_mode();
}

static void test_filesystem_partial_peer(void)
{
	run_partial_peer_mode(FALSE, FALSE);
}

static void test_abstract_partial_peer(void)
{
	run_partial_peer_mode(TRUE, FALSE);
}

static void test_filesystem_partial_header(void)
{
	run_partial_peer_mode(FALSE, TRUE);
}

static void test_abstract_partial_header(void)
{
	run_partial_peer_mode(TRUE, TRUE);
}

void register_ctrlsocket_v2_tests(void);

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ctrlsocket-address/filesystem",
			test_filesystem_address);
	g_test_add_func("/ctrlsocket-address/filesystem-zero-flag",
			test_filesystem_zero_flag);
	g_test_add_func("/ctrlsocket-address/abstract", test_abstract_address);
	g_test_add_func("/ctrlsocket-address/abstract-default-instance",
			test_abstract_default_instance);
	g_test_add_func("/ctrlsocket-address/filesystem-round-trip",
			test_filesystem_round_trip);
	g_test_add_func("/ctrlsocket-address/abstract-round-trip",
			test_abstract_round_trip);
	g_test_add_func("/ctrlsocket-address/filesystem-partial-peer",
			test_filesystem_partial_peer);
	g_test_add_func("/ctrlsocket-address/abstract-partial-peer",
			test_abstract_partial_peer);
	g_test_add_func("/ctrlsocket-address/filesystem-partial-header",
			test_filesystem_partial_header);
	g_test_add_func("/ctrlsocket-address/abstract-partial-header",
			test_abstract_partial_header);
	register_ctrlsocket_v2_tests();
	return g_test_run();
}
