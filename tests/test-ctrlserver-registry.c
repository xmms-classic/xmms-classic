#include <signal.h>
#include <string.h>
#include <fcntl.h>
#include "test-ctrlserver-support.h"
#include "test-ctrlserver-reactor.h"
#include "test-ctrlserver-dispatch.h"

static volatile sig_atomic_t received_signal;

static void record_signal(int signo)
{
	received_signal = signo;
}

static void test_registration_duplicate_and_disconnect(void)
{
	const gchar identity[] = "xmms-prefs";
	XmmsCtrlStatus status;
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int first[2], second[2], third[2];

	registry = xmms_ctrl_registry_new();

	open_pair(first);
	send_request(first[0], CMD_CLIENT_REGISTER, identity,
		     sizeof (identity));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, first[1]), ==,
			XMMS_CTRL_SERVE_KEEP_OPEN);
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));
	recv_reply(first[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	reply = NULL;

	open_pair(second);
	send_request(second[0], CMD_CLIENT_REGISTER, identity,
		     sizeof (identity));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, second[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(second[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 0);
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));
	g_free(reply);
	close_pair(second);

	close(first[0]);
	xmms_ctrl_registry_reap(registry);
	g_assert_false(xmms_ctrl_registry_holds(registry, identity));

	open_pair(third);
	send_request(third[0], CMD_CLIENT_REGISTER, identity,
		     sizeof (identity));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, third[1]), ==,
			XMMS_CTRL_SERVE_KEEP_OPEN);
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));

	close(third[0]);
	xmms_ctrl_registry_free(registry);
}

static void test_unregister_releases_identity(void)
{
	const gchar identity[] = "xmms-prefs";
	XmmsCtrlStatus status;
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int held[2], release[2];

	registry = xmms_ctrl_registry_new();

	open_pair(held);
	send_request(held[0], CMD_CLIENT_REGISTER, identity,
		     sizeof (identity));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, held[1]), ==,
			XMMS_CTRL_SERVE_KEEP_OPEN);
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));

	open_pair(release);
	send_request(release[0], CMD_CLIENT_UNREGISTER, identity,
		     sizeof (identity));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, release[1]),
			==, XMMS_CTRL_SERVE_CLOSE);
	recv_reply(release[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_assert_false(xmms_ctrl_registry_holds(registry, identity));
	g_free(reply);

	close(held[0]);
	close_pair(release);
	xmms_ctrl_registry_free(registry);
}

static void test_registration_reaps_on_unexpected_data(void)
{
	const gchar identity[] = "xmms-prefs";
	XmmsCtrlStatus status;
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gchar byte = 'x';
	gssize written;
	int sv[2];

	registry = xmms_ctrl_registry_new();
	open_pair(sv);
	send_request(sv[0], CMD_CLIENT_REGISTER, identity,
		     sizeof (identity));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_KEEP_OPEN);
	recv_reply(sv[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));

	written = write(sv[0], &byte, 1);
	g_assert_cmpint(written, ==, 1);
	xmms_ctrl_registry_reap(registry);
	g_assert_false(xmms_ctrl_registry_holds(registry, identity));

	close(sv[0]);
	xmms_ctrl_registry_free(registry);
}

static void test_empty_identity_is_rejected(void)
{
	const gchar empty[] = "";
	XmmsCtrlStatus status;
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];

	registry = xmms_ctrl_registry_new();
	open_pair(sv);
	send_request(sv[0], CMD_CLIENT_REGISTER, empty, sizeof (empty));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 0);
	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
}


static void test_partial_registration_times_out_without_blocking_held(void)
{
	const gchar identity[] = "xmms-prefs";
	const gchar partial_identity[] = "partial-client";
	XmmsCtrlStatus status;
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	ClientPktHeader partial = { XMMS_PROTOCOL_VERSION,
				    CMD_CLIENT_REGISTER,
				    sizeof (partial_identity) };
	gpointer reply = NULL;
	ssize_t written;
	int held[2], sender[2];

	registry = xmms_ctrl_registry_new();

	open_pair(held);
	send_request(held[0], CMD_CLIENT_REGISTER, identity,
		     sizeof (identity));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, held[1]), ==,
			XMMS_CTRL_SERVE_KEEP_OPEN);
	recv_reply(held[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));

	open_pair(sender);
	written = write(sender[0], &partial, sizeof (partial));
	g_assert_cmpint(written, ==, sizeof (partial));
	written = write(sender[0], partial_identity, 3);
	g_assert_cmpint(written, ==, 3);
	g_assert_cmpint(xmms_ctrl_serve_one_timeout(&backend, registry,
						    sender[1], 50), ==,
			XMMS_CTRL_SERVE_ERROR);
	g_assert_false(xmms_ctrl_registry_holds(registry,
						partial_identity));
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));

	close_pair(sender);
	close(held[0]);
	xmms_ctrl_registry_reap(registry);
	g_assert_false(xmms_ctrl_registry_holds(registry, identity));
	xmms_ctrl_registry_free(registry);
}

static void test_oversized_registration_is_rejected(void)
{
	const gchar identity[] = "xmms-prefs";
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry;
	ClientPktHeader oversized = { XMMS_PROTOCOL_VERSION,
				      CMD_CLIENT_REGISTER,
				      XMMS_CTRL_MAX_PAYLOAD + 1 };
	ssize_t written;
	int sv[2];

	registry = xmms_ctrl_registry_new();
	open_pair(sv);
	written = write(sv[0], &oversized, sizeof (oversized));
	g_assert_cmpint(written, ==, sizeof (oversized));
	g_assert_cmpint(xmms_ctrl_serve_one_timeout(&backend, registry, sv[1],
						    1000), ==,
			XMMS_CTRL_SERVE_ERROR);
	g_assert_false(xmms_ctrl_registry_holds(registry, identity));
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
}

static gboolean wait_registry_holds(XmmsCtrlRegistry *registry,
				    const gchar *identity, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	for (;;)
	{
		if (xmms_ctrl_registry_holds(registry, identity))
			return TRUE;
		if (g_get_monotonic_time() >= deadline)
			return FALSE;
		g_usleep(10000);
	}
}

static gboolean wait_registration_reply_drained(CtrlReaderThread *state,
						gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	for (;;)
	{
		if (xmms_ctrl_outbox_pending_count(xmms_ctrl_reactor_outbox(state->reactor)) == 0)
			return TRUE;
		if (g_get_monotonic_time() >= deadline)
			return FALSE;
		g_usleep(10000);
	}
}

static void test_registration_lifetime_with_slow_reply(void)
{
	const gchar identity[] = "xmms-prefs";
	const gchar second_identity[] = "second-prefs";
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	CtrlReaderThread state;
	struct sockaddr_un address;
	GThread *thread;
	ServerPktHeader hdr;
	XmmsCtrlStatus status;
	gpointer reply = NULL;
	gint held_fd, ping_fd, duplicate_fd, replacement_fd;

	thread = ctrl_test_reader_start(&state, registry, backend, 5000, 20,
					0, &address);
	held_fd = ctrl_test_connect(&address);
	send_request(held_fd, CMD_CLIENT_REGISTER, identity, sizeof (identity));
	g_assert_true(wait_registry_holds(registry, identity, 2000));
	g_assert_true(wait_registration_reply_drained(&state, 2000));

	ping_fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(ping_fd, 2000);
	send_request(ping_fd, CMD_PING, NULL, 0);
	recv_reply(ping_fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	close(ping_fd);

	ctrl_test_set_recv_timeout(held_fd, 2000);
	recv_reply(held_fd, &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	reply = NULL;
	g_assert_true(wait_registration_reply_drained(&state, 2000));
	g_usleep(20000);
	{
		gchar byte;
		gssize got = recv(held_fd, &byte, 1, MSG_DONTWAIT);

		g_assert_cmpint(got, ==, -1);
		g_assert_cmpint(errno, ==, EAGAIN);
	}
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));

	duplicate_fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(duplicate_fd, 2000);
	send_request(duplicate_fd, CMD_CLIENT_REGISTER, identity,
		     sizeof (identity));
	recv_reply(duplicate_fd, &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 0);
	g_free(reply);
	reply = NULL;
	close(duplicate_fd);
	g_assert_true(xmms_ctrl_registry_holds(registry, identity));

	close(held_fd);
	xmms_ctrl_registry_reap(registry);
	g_assert_false(xmms_ctrl_registry_holds(registry, identity));

	replacement_fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(replacement_fd, 2000);
	send_request(replacement_fd, CMD_CLIENT_REGISTER, second_identity,
		     sizeof (second_identity));
	recv_reply(replacement_fd, &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	g_assert_true(xmms_ctrl_registry_holds(registry, second_identity));
	close(replacement_fd);

	ctrl_test_reader_stop(&state, &address, thread);
	xmms_ctrl_registry_reap(registry);
	xmms_ctrl_registry_free(registry);
}

static void test_registration_status_overflow_keeps_connection(void)
{
	const gchar payload[] = "0123456789012345678901234567890123456789";
	XmmsCtrlOutbox *outbox = xmms_ctrl_outbox_new_with_limits(32, 32);
	int sv[2];

	open_pair(sv);
	g_assert_false(xmms_ctrl_outbox_queue_reply(outbox, sv[1], payload, 40,
						    FALSE, TRUE));
	{
		gint flags = fcntl(sv[1], F_GETFD);

		g_assert_cmpint(flags, >=, 0);
	}
	close_pair(sv);
	xmms_ctrl_outbox_free(outbox);
}

/* Registration through the production request path keeps the client
 * connection open for the registry and answers with a single status. */
static void test_registration_retained_through_dispatch(void)
{
	const gchar identity[] = "xmms-prefs";
	CtrlDispatchHarness harness;
	XmmsCtrlStatus status;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gchar byte;
	gssize got;
	gint fd, duplicate_fd;

	received_signal = 0;
	signal(SIGUSR1, record_signal);
	ctrl_dispatch_harness_start(&harness);
	ctrl_dispatch_harness_freeze_after(&harness, 1);

	fd = ctrl_test_connect(&harness.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_CLIENT_REGISTER, identity, sizeof (identity));
	g_assert_true(ctrl_dispatch_harness_wait_served(&harness, 1, 2000));
	g_assert_true(wait_registry_holds(harness.registry, identity, 2000));
	ctrl_dispatch_harness_unfreeze(&harness);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (status));
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	reply = NULL;

	/* The status is the only frame and the server keeps the fd. */
	got = recv(fd, &byte, 1, MSG_DONTWAIT);
	g_assert_cmpint(got, ==, -1);
	g_assert_cmpint(errno, ==, EAGAIN);
	g_assert_false(ctrl_test_wait_for_peer_close(fd, 200));
	g_assert_true(xmms_ctrl_registry_signal(harness.registry, identity,
						SIGUSR1));
	g_assert_cmpint(received_signal, ==, SIGUSR1);

	/* A duplicate registration is refused and closed by the same path. */
	duplicate_fd = ctrl_test_connect(&harness.address);
	ctrl_test_set_recv_timeout(duplicate_fd, 2000);
	send_request(duplicate_fd, CMD_CLIENT_REGISTER, identity,
		     sizeof (identity));
	recv_reply(duplicate_fd, &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 0);
	g_free(reply);
	reply = NULL;
	g_assert_true(ctrl_test_wait_for_peer_close(duplicate_fd, 2000));
	close(duplicate_fd);

	close(fd);
	xmms_ctrl_registry_reap(harness.registry);
	g_assert_false(xmms_ctrl_registry_holds(harness.registry, identity));
	ctrl_dispatch_harness_stop(&harness);
	signal(SIGUSR1, SIG_DFL);
}

void register_ctrlserver_registry_client_tests(void);
void register_ctrlserver_v2_tests(void);
void register_ctrlserver_subscription_tests(void);
void register_ctrlserver_plugin_state_tests(void);
void register_ctrlsubscription_client_tests(void);

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ctrlserver/registration",
			test_registration_duplicate_and_disconnect);
	g_test_add_func("/ctrlserver/unregister",
			test_unregister_releases_identity);
	g_test_add_func("/ctrlserver/registration-unexpected-data",
			test_registration_reaps_on_unexpected_data);
	g_test_add_func("/ctrlserver/empty-identity",
			test_empty_identity_is_rejected);
	g_test_add_func("/ctrlserver/partial-registration-deadline",
			test_partial_registration_times_out_without_blocking_held);
	g_test_add_func("/ctrlserver/registration-payload-limit",
			test_oversized_registration_is_rejected);
	g_test_add_func("/ctrlserver/registration-lifetime-slow",
			test_registration_lifetime_with_slow_reply);
	g_test_add_func("/ctrlserver/registration-status-overflow",
			test_registration_status_overflow_keeps_connection);
	g_test_add_func("/ctrlserver/registration-retained",
			test_registration_retained_through_dispatch);
	register_ctrlserver_registry_client_tests();
	register_ctrlserver_v2_tests();
	register_ctrlserver_subscription_tests();
	register_ctrlserver_plugin_state_tests();
	register_ctrlsubscription_client_tests();
	return g_test_run();
}
