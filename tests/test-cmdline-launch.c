#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "libxmms/xmmsctrl.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif
#ifndef CMDLINE_DENY_SOCKET_LIB
#define CMDLINE_DENY_SOCKET_LIB "libcmdline-deny-self-socket.so"
#endif
#ifndef CMDLINE_PACING_OUTPUT
#define CMDLINE_PACING_OUTPUT "libfixture-pacing-output.so"
#endif

#define LAUNCH_CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"playlist_x=20\n" \
	"playlist_y=252\n" \
	"playlist_visible=FALSE\n" \
	"equalizer_visible=FALSE\n" \
	"skin_autoscale=FALSE\n" \
	"get_info_on_demand=FALSE\n" \
	"no_playlist_advance=TRUE\n"

#define WAIT_ATTEMPTS 500
#define WAIT_DELAY_US 20000

static gchar *runtime_root;
static gchar *display_name;
static gchar *alsa_config;
static GPid xvfb_pid;
static gchar *socket_path;
static guint scenario_number;

static void wait_for_length(gint expected)
{
	gint length = -1;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		length = xmms_remote_get_playlist_length(0);
		if (length == expected)
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpint(length, ==, expected);
}

static void wait_for_position(gint expected)
{
	gint position = -1;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		position = xmms_remote_get_playlist_pos(0);
		if (position == expected)
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpint(position, ==, expected);
}

static void wait_for_playing(gboolean expected)
{
	gboolean playing = !expected;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		playing = xmms_remote_is_playing(0);
		if (playing == expected)
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpint(playing, ==, expected);
}

static void wait_for_queue_length(gint expected)
{
	gint length = -1;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		length = xmms_remote_get_playqueue_length(0);
		if (length == expected)
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpint(length, ==, expected);
}

static void assert_playlist_file(gint position, const gchar *expected)
{
	gchar *actual = xmms_remote_get_playlist_file(0, position);

	g_assert_cmpstr(actual, ==, expected);
	g_free(actual);
}

static void append_le16(GByteArray *wav, guint16 value)
{
	guint8 bytes[2] = { value & 0xff, (value >> 8) & 0xff };

	g_byte_array_append(wav, bytes, sizeof bytes);
}

static void append_le32(GByteArray *wav, guint32 value)
{
	guint8 bytes[4] = {
		value & 0xff, (value >> 8) & 0xff,
		(value >> 16) & 0xff, (value >> 24) & 0xff
	};

	g_byte_array_append(wav, bytes, sizeof bytes);
}

static gchar *write_wav(const gchar *name, guint seconds)
{
	const guint data_bytes = 8000u * seconds;
	const guint total_bytes = 36u + data_bytes;
	g_autoptr(GByteArray) wav = g_byte_array_new();
	gchar *path = g_build_filename(runtime_root, name, NULL);
	guint8 *silence = g_malloc0(data_bytes);

	g_byte_array_append(wav, (const guint8 *) "RIFF", 4);
	append_le32(wav, total_bytes);
	g_byte_array_append(wav, (const guint8 *) "WAVEfmt ", 8);
	append_le32(wav, 16);
	append_le16(wav, 1);
	append_le16(wav, 1);
	append_le32(wav, 8000);
	append_le32(wav, 8000);
	append_le16(wav, 1);
	append_le16(wav, 8);
	g_byte_array_append(wav, (const guint8 *) "data", 4);
	append_le32(wav, data_bytes);
	g_byte_array_append(wav, silence, data_bytes);
	g_free(silence);
	{
		gboolean written = g_file_set_contents(
			path, (const gchar *) wav->data, wav->len, NULL);

		g_assert_true(written);
	}
	return path;
}

static void install_pacing_output(const gchar *home)
{
	gchar *directory = g_build_filename(home, ".xmms", "Plugins", "Output",
					    NULL);
	gchar *destination = g_build_filename(directory,
					      "libfixture-pacing-output.so", NULL);
	gchar *contents = NULL;
	gsize length = 0;

	g_mkdir_with_parents(directory, 0700);
	{
		gboolean read_ok = g_file_get_contents(CMDLINE_PACING_OUTPUT,
						       &contents, &length, NULL);
		gboolean written;

		g_assert_true(read_ok);
		written = g_file_set_contents(destination, contents, length,
					      NULL);
		g_assert_true(written);
	}
	g_chmod(destination, 0700);
	g_free(contents);
	g_free(destination);
	g_free(directory);
}

static gchar *scenario_home(void)
{
	gchar *name = g_strdup_printf("home-%u", ++scenario_number);
	gchar *home = g_build_filename(runtime_root, name, NULL);
	gchar *plugin;
	gchar *config;

	g_free(name);
	g_mkdir_with_parents(home, 0700);
	install_pacing_output(home);
	plugin = g_build_filename(home, ".xmms", "Plugins", "Output",
				  "libfixture-pacing-output.so", NULL);
	config = g_strdup_printf(LAUNCH_CONFIG "output_plugin=%s\n", plugin);
	test_write_config(home, config);
	g_free(config);
	g_free(plugin);
	return home;
}

static void write_playlist(const gchar *home, const gchar *first,
			   const gchar *second)
{
	GString *content = g_string_new(NULL);
	gchar *directory = g_build_filename(home, ".xmms", NULL);
	gchar *filename = g_build_filename(directory, "xmms.m3u", NULL);
	gboolean written;

	g_string_append_printf(content, "%s\n", first);
	if (second)
		g_string_append_printf(content, "%s\n", second);
	g_mkdir_with_parents(directory, 0700);
	written = g_file_set_contents(filename, content->str, -1, NULL);
	g_assert_true(written);
	g_string_free(content, TRUE);
	g_free(filename);
	g_free(directory);
}

static GPid spawn_player(const gchar *home, const gchar *const *arguments,
			 gboolean deny_self_socket)
{
	const gchar *argv[16];
	guint argc = 0;
	gchar **environment;
	GPid child = 0;

	argv[argc++] = XMMS_BINARY;
	while (*arguments && argc < G_N_ELEMENTS(argv) - 1)
		argv[argc++] = *arguments++;
	argv[argc] = NULL;

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", runtime_root, TRUE);
	environment = g_environ_setenv(environment, "DISPLAY", display_name, TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11", TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo", TRUE);
	environment = g_environ_setenv(environment, "GTK_USE_PORTAL", "0", TRUE);
	environment = g_environ_setenv(environment, "ALSA_CONFIG_PATH",
				       alsa_config, TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	environment = g_environ_unsetenv(environment, "LD_PRELOAD");
	if (deny_self_socket)
	{
		environment = g_environ_setenv(environment, "LD_PRELOAD",
					       CMDLINE_DENY_SOCKET_LIB, TRUE);
		environment = g_environ_setenv(environment, "XMMS_TEST_DENY_SOCKET",
					       socket_path, TRUE);
	}
	else
		environment = g_environ_unsetenv(environment,
						 "XMMS_TEST_DENY_SOCKET");
	test_spawn_with_env(argv, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

static void wait_for_running(void)
{
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (xmms_remote_is_running(0))
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assertion_message(G_LOG_DOMAIN, __FILE__, __LINE__, G_STRFUNC,
			    "player did not start listening on its control socket");
}

static void wait_for_clean_exit(GPid child)
{
	gint status = 0;
	gboolean exited = FALSE;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (waitpid(child, &status, WNOHANG) == child)
		{
			exited = TRUE;
			break;
		}
		g_usleep(WAIT_DELAY_US);
	}
	if (!exited)
	{
		test_terminate_child(child);
		g_assertion_message(G_LOG_DOMAIN, __FILE__, __LINE__,
				    G_STRFUNC,
				    "command-line client did not exit");
	}
	g_spawn_close_pid(child);
	{
		gboolean exited_normally = WIFEXITED(status);
		gint exit_status = WEXITSTATUS(status);

		g_assert_true(exited_normally);
		g_assert_cmpint(exit_status, ==, 0);
	}
}

static void test_open_and_play_startup_files_without_self_socket(void)
{
	gchar *home = scenario_home();
	g_autofree gchar *first = write_wav("open-first.wav", 8);
	g_autofree gchar *second = write_wav("open-second.wav", 8);
	const gchar *arguments[] = { first, second, NULL };
	GPid child;

	write_playlist(home, "/tmp/stale-entry.wav", NULL);
	child = spawn_player(home, arguments, TRUE);
	wait_for_length(2);
	assert_playlist_file(0, first);
	assert_playlist_file(1, second);
	wait_for_position(0);
	wait_for_playing(TRUE);
	test_terminate_child(child);
	test_remove_tree(home);
	g_free(home);
}

static void test_enqueue_and_play_startup_file_at_tail(void)
{
	gchar *home = scenario_home();
	g_autofree gchar *first = write_wav("enqueue-first.wav", 8);
	g_autofree gchar *second = write_wav("enqueue-second.wav", 8);
	const gchar *arguments[] = {
		"--enqueue", "--play", second, NULL
	};
	GPid child;

	write_playlist(home, first, NULL);
	child = spawn_player(home, arguments, TRUE);
	wait_for_length(2);
	assert_playlist_file(0, first);
	assert_playlist_file(1, second);
	wait_for_position(1);
	wait_for_playing(TRUE);
	test_terminate_child(child);
	test_remove_tree(home);
	g_free(home);
}

static void test_queue_startup_file_without_playing(void)
{
	gchar *home = scenario_home();
	g_autofree gchar *first = write_wav("queue-first.wav", 8);
	g_autofree gchar *second = write_wav("queue-second.wav", 8);
	const gchar *arguments[] = { "--queue", second, NULL };
	GPid child;

	write_playlist(home, first, NULL);
	child = spawn_player(home, arguments, TRUE);
	wait_for_length(2);
	assert_playlist_file(0, first);
	assert_playlist_file(1, second);
	wait_for_queue_length(1);
	g_assert_cmpint(xmms_remote_get_playqueue_pos_from_playlist_pos(0, 1),
			==, 0);
	wait_for_playing(FALSE);
	test_terminate_child(child);
	test_remove_tree(home);
	g_free(home);
}

static void test_session_targeted_invocation_stays_remote(void)
{
	gchar *home = scenario_home();
	g_autofree gchar *first = write_wav("remote-first.wav", 8);
	g_autofree gchar *second = write_wav("remote-second.wav", 8);
	const gchar *startup_arguments[] = { first, NULL };
	const gchar *enqueue_arguments[] = {
		"-n", "0", "--enqueue", second, NULL
	};
	const gchar *stop_arguments[] = { "-n", "0", "--stop", NULL };
	GPid child;
	GPid enqueue;
	GPid stop;

	child = spawn_player(home, startup_arguments, TRUE);
	wait_for_length(1);
	wait_for_position(0);
	wait_for_playing(TRUE);

	enqueue = spawn_player(home, enqueue_arguments, FALSE);
	wait_for_clean_exit(enqueue);
	wait_for_length(2);
	assert_playlist_file(0, first);
	assert_playlist_file(1, second);
	wait_for_playing(TRUE);

	stop = spawn_player(home, stop_arguments, FALSE);
	wait_for_clean_exit(stop);
	wait_for_playing(FALSE);

	test_terminate_child(child);
	test_remove_tree(home);
	g_free(home);
}

int main(int argc, char **argv)
{
	const gchar *tmp = g_getenv("TMPDIR");
	g_autofree gchar *template = g_build_filename(
		tmp && *tmp ? tmp : "/tmp", "xmms-cmdline-launch-XXXXXX", NULL);

	g_assert_nonnull(g_mkdtemp(template));
	runtime_root = g_strdup(template);
	g_setenv("HOME", runtime_root, TRUE);
	g_setenv("TMPDIR", runtime_root, TRUE);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("XMMS_USER_DIR");
	alsa_config = g_build_filename(runtime_root, "alsa-null.conf", NULL);
	{
		gboolean written = g_file_set_contents(
			alsa_config,
			"pcm.!default {\n\ttype null\n}\n"
			"ctl.!default {\n\ttype null\n}\n", -1, NULL);

		g_assert_true(written);
	}
	socket_path = g_strdup_printf("%s/xmms_%s.0", runtime_root,
				      g_get_user_name());
	g_test_init(&argc, &argv, NULL);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb_pid, &display_name));
	g_test_add_func("/cmdline-launch/open-and-play-without-self-socket",
			test_open_and_play_startup_files_without_self_socket);
	g_test_add_func("/cmdline-launch/enqueue-and-play-at-tail",
			test_enqueue_and_play_startup_file_at_tail);
	g_test_add_func("/cmdline-launch/queue-startup-file",
			test_queue_startup_file_without_playing);
	g_test_add_func("/cmdline-launch/session-targeted-stays-remote",
			test_session_targeted_invocation_stays_remote);
	{
		gint result = g_test_run();

		test_terminate_child(xvfb_pid);
		test_remove_tree(runtime_root);
		g_free(socket_path);
		g_free(alsa_config);
		g_free(display_name);
		g_free(runtime_root);
		return result;
	}
}
