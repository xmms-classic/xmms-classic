#include <glib.h>
#include <glib/gstdio.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "../libxmms/xmmsctrl.h"
#include "../libxmms/xmmsctrl_internal.h"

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
	return g_test_run();
}
