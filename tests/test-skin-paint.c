#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include "test-spawn-common.h"
#include "test-x11-capture.h"
#include "libxmms/xmmsctrl.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define WAIT_ATTEMPTS 300
#define WAIT_DELAY_US 20000
#define WAV_SECONDS 1

#define PAINT_CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"player_visible=TRUE\n" \
	"playlist_x=320\n" \
	"playlist_y=20\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_x=650\n" \
	"equalizer_y=20\n" \
	"equalizer_visible=TRUE\n" \
	"skin_autoscale=FALSE\n" \
	"save_window_positions=FALSE\n" \
	"show_wm_decorations=FALSE\n" \
	"dim_titlebar=FALSE\n" \
	"vis_type=2\n" \
	"autoscroll_songname=FALSE\n" \
	"smooth_title_scroll=FALSE\n" \
	"no_playlist_advance=FALSE\n" \
	"repeat=FALSE\n" \
	"output_plugin=libdisk_writer.so\n"

typedef struct
{
	XImage *main;
	XImage *playlist;
	XImage *eq;
} Shots;

static gchar *runtime_root;
static gchar *socket_tmp;
static gchar *scene_display;
static Display *scene_conn;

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

static void write_wav(const gchar *path)
{
	const guint data_bytes = 8000u * WAV_SECONDS;
	g_autoptr(GByteArray) wav = g_byte_array_new();
	guint8 *silence = g_malloc0(data_bytes);
	gboolean written;

	g_byte_array_append(wav, (const guint8 *) "RIFF", 4);
	append_le32(wav, 36u + data_bytes);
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
	written = g_file_set_contents(path, (const gchar *) wav->data,
				      wav->len, NULL);
	g_assert_true(written);
}

static void write_playlist(const gchar *home, const gchar *track)
{
	gchar *directory = g_build_filename(home, ".xmms", NULL);
	gchar *filename = g_build_filename(directory, "xmms.m3u", NULL);
	gchar *content = g_strdup_printf("%s\n", track);
	gboolean written;

	g_mkdir_with_parents(directory, 0700);
	written = g_file_set_contents(filename, content, -1, NULL);
	g_assert_true(written);
	g_free(content);
	g_free(filename);
	g_free(directory);
}

static void write_scenario_config(const gchar *home, const gchar *out_dir)
{
	gchar *config = g_strdup_printf(PAINT_CONFIG
					"[disk_writer]\nfile_path=%s\n",
					out_dir);

	test_write_config(home, config);
	g_free(config);
}

static gchar **configure_env(gchar **environment, const gchar *home)
{
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", socket_tmp,
				       TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11", TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo",
				       TRUE);
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_unsetenv(environment,
					 "XMMS_SOCKET_ABSTRACT");
	return environment;
}

static GPid spawn_player(const gchar *home, const gchar *trace_path,
			 gboolean trace)
{
	const gchar *arguments[] = { XMMS_BINARY, NULL };
	gchar **environment = g_get_environ();
	GPid child = 0;

	environment = configure_env(environment, home);
	environment = g_environ_setenv(environment, "DISPLAY", scene_display,
				       TRUE);
	environment = g_environ_setenv(environment, "XMMS_TRACE",
				       trace ? "1" : "0", TRUE);
	if (trace_path)
		environment = g_environ_setenv(environment, "XMMS_TRACE_FILE",
					       trace_path, TRUE);
	environment = g_environ_setenv(environment, "XMMS_TRACE_CORRELATION",
				       "skin-paint", TRUE);
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

static gboolean wait_for_running(void)
{
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (xmms_remote_is_running(0))
			return TRUE;
		g_usleep(WAIT_DELAY_US);
	}
	return FALSE;
}

static void send_alt_key(Window window, KeySym keysym)
{
	KeyCode alt = XKeysymToKeycode(scene_conn, XK_Alt_L);
	KeyCode key = XKeysymToKeycode(scene_conn, keysym);

	XSetInputFocus(scene_conn, window, RevertToParent, CurrentTime);
	XTestFakeKeyEvent(scene_conn, alt, True, CurrentTime);
	XTestFakeKeyEvent(scene_conn, key, True, CurrentTime);
	XTestFakeKeyEvent(scene_conn, key, False, CurrentTime);
	XTestFakeKeyEvent(scene_conn, alt, False, CurrentTime);
	XSync(scene_conn, False);
}

static gboolean wait_for_window_gone(const gchar *title)
{
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (test_find_mapped_window(scene_conn,
					    DefaultRootWindow(scene_conn),
					    title) == None)
			return TRUE;
		g_usleep(WAIT_DELAY_US);
	}
	return FALSE;
}

static Window wait_for_window(const gchar *title)
{
	return test_wait_for_window_attempts(scene_conn, title, WAIT_ATTEMPTS);
}

static gboolean wait_for_playback_eof(const gchar *out_dir)
{
	gchar *path = g_build_filename(out_dir, "tone.wav", NULL);
	gboolean done = FALSE;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		struct stat info;

		if (g_stat(path, &info) == 0 && info.st_size > 44 &&
		    !xmms_remote_is_playing(0))
		{
			done = TRUE;
			break;
		}
		g_usleep(WAIT_DELAY_US);
	}
	g_free(path);
	return done;
}

static void grab_shots(Shots *shots)
{
	Window main = wait_for_window("XMMS");
	Window playlist = wait_for_window("XMMS Playlist");
	Window eq = wait_for_window("XMMS Equalizer");

	g_assert_cmpuint(main, !=, None);
	g_assert_cmpuint(playlist, !=, None);
	g_assert_cmpuint(eq, !=, None);
	test_wait_for_stable_frame(scene_conn, main, &shots->main);
	test_wait_for_stable_frame(scene_conn, playlist, &shots->playlist);
	test_wait_for_stable_frame(scene_conn, eq, &shots->eq);
}

static void free_shots(Shots *shots)
{
	XDestroyImage(shots->main);
	XDestroyImage(shots->playlist);
	XDestroyImage(shots->eq);
}

static gchar *prepare_home(const gchar *name, const gchar *track)
{
	gchar *home = g_build_filename(runtime_root, name, NULL);
	gchar *out_dir = g_build_filename(home, "out", NULL);

	g_mkdir_with_parents(out_dir, 0700);
	write_scenario_config(home, out_dir);
	write_playlist(home, track);
	g_free(out_dir);
	return home;
}

static void stop_player(GPid child)
{
	xmms_remote_quit(0);
	if (!test_wait_child_exits(child))
		test_terminate_child(child);
	else
		g_spawn_close_pid(child);
}

static gsize trace_size(const gchar *path)
{
	struct stat info;

	if (g_stat(path, &info) != 0)
		return 0;
	return (gsize) info.st_size;
}

static guint trace_stage_count(const gchar *path, gsize offset,
			       const gchar *stage)
{
	gchar *contents = NULL;
	gsize length = 0;
	gchar *needle = g_strdup_printf("\"stage\":\"%s\"", stage);
	guint count = 0;
	const gchar *cursor;

	if (!g_file_get_contents(path, &contents, &length, NULL))
	{
		g_free(needle);
		return 0;
	}
	if (offset > length)
		offset = length;
	cursor = contents + offset;
	while ((cursor = strstr(cursor, needle)) != NULL)
	{
		count++;
		cursor += strlen(needle);
	}
	g_free(contents);
	g_free(needle);
	return count;
}

static gboolean wait_for_trace_stage(const gchar *path, const gchar *stage,
				     guint target)
{
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (trace_stage_count(path, 0, stage) >= target)
			return TRUE;
		g_usleep(WAIT_DELAY_US);
	}
	return FALSE;
}

static void test_hidden_playback_restores_pixels(void)
{
	gchar *track = g_build_filename(runtime_root, "tone.wav", NULL);
	Shots reference, restored;
	gchar *ref_home = prepare_home("reference", track);
	gchar *ref_out = g_build_filename(ref_home, "out", NULL);
	gchar *hid_home = prepare_home("hidden", track);
	gchar *hid_out = g_build_filename(hid_home, "out", NULL);
	gchar *trace_path = g_build_filename(hid_home, "trace.jsonl", NULL);
	GPid child;
	Window main, playlist, eq;
	gsize offset;
	guint tick_ends, draws, paints, ticks;

	child = spawn_player(ref_home, NULL, FALSE);
	g_assert_true(wait_for_running());
	xmms_remote_play(0);
	g_assert_true(wait_for_playback_eof(ref_out));
	grab_shots(&reference);
	stop_player(child);

	child = spawn_player(hid_home, trace_path, TRUE);
	g_assert_true(wait_for_running());
	main = wait_for_window("XMMS");
	playlist = wait_for_window("XMMS Playlist");
	eq = wait_for_window("XMMS Equalizer");
	g_assert_cmpuint(main, !=, None);
	g_assert_cmpuint(playlist, !=, None);
	g_assert_cmpuint(eq, !=, None);

	send_alt_key(main, XK_e);
	g_assert_true(wait_for_window_gone("XMMS Playlist"));
	send_alt_key(main, XK_g);
	g_assert_true(wait_for_window_gone("XMMS Equalizer"));
	send_alt_key(main, XK_w);
	g_assert_true(wait_for_window_gone("XMMS"));

	tick_ends = trace_stage_count(trace_path, 0, "player.tick.end");
	g_assert_true(wait_for_trace_stage(trace_path, "player.tick.end",
					   tick_ends + 2));
	offset = trace_size(trace_path);
	xmms_remote_play(0);
	g_assert_true(wait_for_playback_eof(hid_out));
	tick_ends = trace_stage_count(trace_path, 0, "player.tick.end");
	g_assert_true(wait_for_trace_stage(trace_path, "player.tick.end",
					   tick_ends + 1));
	draws = trace_stage_count(trace_path, offset, "input.draw");
	paints = trace_stage_count(trace_path, offset, "input.paint");
	ticks = trace_stage_count(trace_path, offset, "player.tick.begin");
	g_test_message("hidden trace: draws=%u paints=%u ticks=%u",
		       draws, paints, ticks);
	g_assert_cmpuint(draws, ==, 0);
	g_assert_cmpuint(paints, ==, 0);
	g_assert_cmpuint(ticks, >, 0);

	xmms_remote_show_skinned_windows(0);
	grab_shots(&restored);
	g_assert_cmpint(test_count_pixel_diffs(reference.main,
					       restored.main), ==, 0);
	g_assert_cmpint(test_count_pixel_diffs(reference.playlist,
					       restored.playlist), ==, 0);
	g_assert_cmpint(test_count_pixel_diffs(reference.eq,
					       restored.eq), ==, 0);

	free_shots(&reference);
	free_shots(&restored);
	stop_player(child);
	g_free(trace_path);
	g_free(hid_out);
	g_free(hid_home);
	g_free(ref_out);
	g_free(ref_home);
	g_free(track);
}

int main(int argc, char **argv)
{
	GPid xvfb_pid = 0;
	gchar *track;
	int result;

	runtime_root = g_dir_make_tmp("xmms-skin-paint-XXXXXX", NULL);
	g_assert_nonnull(runtime_root);
	socket_tmp = g_strdup(g_get_tmp_dir());
	g_unsetenv("XMMS_USER_DIR");
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_test_init(&argc, &argv, NULL);
	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &scene_display))
	{
		g_test_skip("Xvfb is not available");
		test_remove_tree(runtime_root);
		g_free(runtime_root);
		g_free(socket_tmp);
		return 0;
	}
	scene_conn = XOpenDisplay(scene_display);
	g_assert_nonnull(scene_conn);
	XSetErrorHandler(test_record_x_error);
	track = g_build_filename(runtime_root, "tone.wav", NULL);
	write_wav(track);
	g_free(track);
	g_test_add_func("/skin-paint/hidden-playback-restores-pixels",
			test_hidden_playback_restores_pixels);

	result = g_test_run();
	XCloseDisplay(scene_conn);
	test_terminate_child(xvfb_pid);
	g_free(scene_display);
	test_remove_tree(runtime_root);
	g_free(runtime_root);
	g_free(socket_tmp);
	return result;
}
