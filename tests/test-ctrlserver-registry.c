#include <string.h>
#include "test-ctrlserver-support.h"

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
	gint64 started;
	gint64 elapsed;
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
	started = g_get_monotonic_time();
	g_assert_cmpint(xmms_ctrl_serve_one_timeout(&backend, registry,
						    sender[1], 50), ==,
			XMMS_CTRL_SERVE_ERROR);
	elapsed = g_get_monotonic_time() - started;
	g_assert_cmpint(elapsed, <, G_USEC_PER_SEC);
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
	gint64 started;
	gint64 elapsed;
	ssize_t written;
	int sv[2];

	registry = xmms_ctrl_registry_new();
	open_pair(sv);
	written = write(sv[0], &oversized, sizeof (oversized));
	g_assert_cmpint(written, ==, sizeof (oversized));
	started = g_get_monotonic_time();
	g_assert_cmpint(xmms_ctrl_serve_one_timeout(&backend, registry, sv[1],
						    1000), ==,
			XMMS_CTRL_SERVE_ERROR);
	elapsed = g_get_monotonic_time() - started;
	g_assert_cmpint(elapsed, <, G_USEC_PER_SEC / 2);
	g_assert_false(xmms_ctrl_registry_holds(registry, identity));
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
}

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
	return g_test_run();
}
