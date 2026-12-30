#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>

#include "test-spawn-common.h"
#include "ui-case-set.h"
#include "xmmsctrl.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define JTF_ENTRIES 100000
#define JTF_REPRESENTATIVE_ENTRIES 1000
#define JTF_START_ATTEMPTS 3000
#define JTF_WAIT_ATTEMPTS 1000
#define JTF_WAIT_DELAY_US 20000
#define JTF_TARGET_POSITION 102

#define JTF_CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"playlist_x=20\n" \
	"playlist_y=252\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=FALSE\n" \
	"skin_autoscale=FALSE\n" \
	"sort_jump_to_file=TRUE\n" \
	"no_playlist_advance=TRUE\n"

static gint jtf_entry_count(void)
{
	return ui_case_set_representative() ?
		JTF_REPRESENTATIVE_ENTRIES : JTF_ENTRIES;
}

static void append_generated_entry(GString *content, const gchar *home,
				   const gchar *name)
{
	gchar *path = g_build_filename(home, name, NULL);

	g_string_append_printf(content, "%s\n", path);
	g_free(path);
}

static void write_generated_playlist(const gchar *home)
{
	gchar *directory = g_build_filename(home, ".xmms", NULL);
	gchar *filename = g_build_filename(directory, "xmms.m3u", NULL);
	GString *content = g_string_new("");
	gboolean written;
	gint entries = jtf_entry_count();
	gint i;

	g_mkdir_with_parents(directory, 0700);
	for (i = 0; i < entries; i++)
	{
		gchar *name;

		if (i == 100)
			append_generated_entry(content, home,
					       "xmms-wheel-needle-z.mp3");
		else if (i == 101)
			append_generated_entry(content, home,
					       "xmms-wheel-needle-a.mp3");
		else if (i == 102)
			append_generated_entry(content, home,
					       "xmms-wheel-needle-m.mp3");
		else if (i == 103)
			append_generated_entry(content, home,
					       "xmms-wheel-neon.mp3");
		else if (i == 104)
			append_generated_entry(content, home,
					       "xmms-wheel-neep.mp3");
		else if (i == 105)
			append_generated_entry(content, home,
					       "xmms-wheel-needful.mp3");
		else if (i == 106)
			append_generated_entry(content, home,
					       "xmms-wheel-needlf.mp3");
		else
		{
			name = g_strdup_printf("xmms-wheel-entry-%05d.mp3", i);
			append_generated_entry(content, home, name);
			g_free(name);
		}
	}
	written = g_file_set_contents(filename, content->str, -1, NULL);
	g_assert_true(written);
	g_string_free(content, TRUE);
	g_free(filename);
	g_free(directory);
}

static void launch_jtf(const gchar *display_name, Window *main_out,
		       Window *playlist_out, GPid *child_out,
		       Display **display_out, gchar **runtime_out,
		       gchar **trace_out)
{
	gchar *runtime_directory;
	gchar *trace_path;
	gchar **environment;
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	GPid child = 0;
	Display *display;
	Window main_window, playlist_window;
	GError *error = NULL;

	runtime_directory = g_dir_make_tmp("xmms-jtf-ui-XXXXXX", &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	test_write_config(runtime_directory, JTF_CONFIG);
	write_generated_playlist(runtime_directory);
	trace_path = g_build_filename(runtime_directory, "trace.jsonl", NULL);

	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", runtime_directory,
				       TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", runtime_directory,
				       TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_setenv(environment, "XMMS_TRACE", "1", TRUE);
	environment = g_environ_setenv(environment, "XMMS_TRACE_FILE",
				       trace_path, TRUE);
	environment = g_environ_setenv(environment, "XMMS_TRACE_CORRELATION",
				       "jtf", TRUE);
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	if (display_name)
		environment = g_environ_setenv(environment, "DISPLAY",
					       display_name, TRUE);
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);

	main_window = test_wait_for_window_attempts(display, "XMMS",
						    JTF_START_ATTEMPTS);
	g_assert_cmpuint(main_window, !=, None);
	playlist_window = test_wait_for_window_attempts(display,
							"XMMS Playlist",
							JTF_START_ATTEMPTS);
	g_assert_cmpuint(playlist_window, !=, None);
	*main_out = main_window;
	*playlist_out = playlist_window;
	*child_out = child;
	*display_out = display;
	*runtime_out = runtime_directory;
	*trace_out = trace_path;
}

static gint remote_query(const gchar *runtime_directory, const gchar *mode)
{
	gchar *self = g_file_read_link("/proc/self/exe", NULL);
	const gchar *arguments[] = { self, mode, NULL };
	gchar **environment;
	gchar *output = NULL;
	gint status = 0;
	gint value;
	GError *error = NULL;

	g_assert_nonnull(self);
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", runtime_directory,
				       TRUE);
	environment = g_environ_setenv(environment, "TMPDIR",
				       runtime_directory, TRUE);
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	g_assert_true(g_spawn_sync(NULL, (gchar **) arguments, environment,
				   G_SPAWN_DEFAULT, NULL, NULL, &output, NULL,
				   &status, &error));
	g_assert_no_error(error);
	g_assert_cmpint(status, ==, 0);
	value = output ? atoi(output) : -1;
	g_free(output);
	g_strfreev(environment);
	g_free(self);
	return value;
}

static void remote_add(const gchar *runtime_directory, const gchar *path)
{
	gchar *self = g_file_read_link("/proc/self/exe", NULL);
	const gchar *arguments[] = { self, "--remote-add", path, NULL };
	gchar **environment;
	gint status = 0;
	GError *error = NULL;

	g_assert_nonnull(self);
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", runtime_directory,
				       TRUE);
	environment = g_environ_setenv(environment, "TMPDIR",
				       runtime_directory, TRUE);
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	g_assert_true(g_spawn_sync(NULL, (gchar **) arguments, environment,
				   G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL,
				   &status, &error));
	g_assert_no_error(error);
	g_assert_cmpint(status, ==, 0);
	g_strfreev(environment);
	g_free(self);
}

static void wait_for_playlist_length(const gchar *runtime_directory)
{
	gint expected = jtf_entry_count();
	gint length = -1;
	guint i;

	for (i = 0; i < JTF_WAIT_ATTEMPTS; i++)
	{
		length = remote_query(runtime_directory, "--remote-get-length");
		if (length == expected)
			return;
		g_usleep(JTF_WAIT_DELAY_US);
	}
	g_assert_cmpint(length, ==, expected);
}

static void send_key(Display *display, Window window, KeySym keysym)
{
	KeyCode key = XKeysymToKeycode(display, keysym);

	g_assert_cmpuint(key, !=, 0);
	XSetInputFocus(display, window, RevertToParent, CurrentTime);
	XSync(display, False);
	g_usleep(5000);
	XTestFakeKeyEvent(display, key, True, CurrentTime);
	XTestFakeKeyEvent(display, key, False, CurrentTime);
	XSync(display, False);
}

static gsize file_size(const gchar *path)
{
	gchar *contents = NULL;
	gsize length = 0;

	if (g_file_get_contents(path, &contents, &length, NULL))
		g_free(contents);
	return length;
}

static gboolean trace_has(const gchar *path, const gchar *needle)
{
	gchar *contents = NULL;
	gboolean found = FALSE;

	if (g_file_get_contents(path, &contents, NULL, NULL))
	{
		found = strstr(contents, needle) != NULL;
		g_free(contents);
	}
	return found;
}

static void wait_for_trace(const gchar *path, const gchar *needle)
{
	guint i;

	for (i = 0; i < JTF_WAIT_ATTEMPTS; i++)
	{
		if (trace_has(path, needle))
			return;
		g_usleep(JTF_WAIT_DELAY_US);
	}
	g_assert_true(trace_has(path, needle));
}

static guint count_trace_stage(const gchar *path, gsize offset,
			       const gchar *stage)
{
	gchar *contents = NULL;
	gsize length = 0;
	const gchar *cursor;
	const gchar *line;
	gchar *copy;
	gboolean loaded;
	guint count = 0;

	loaded = g_file_get_contents(path, &contents, &length, NULL);
	g_assert_true(loaded);
	copy = g_strdup(offset <= length ? contents + offset : contents);
	g_free(contents);
	cursor = copy;
	while ((line = strchr(cursor, '\n')) != NULL)
	{
		gchar *row = g_strndup(cursor, (gsize) (line - cursor));

		if (strstr(row, stage))
			count++;
		g_free(row);
		cursor = line + 1;
	}
	g_free(copy);
	return count;
}

static gboolean wait_for_window_gone(Display *display, const gchar *title)
{
	guint i;

	for (i = 0; i < JTF_WAIT_ATTEMPTS; i++)
	{
		if (test_find_mapped_window(display,
					    DefaultRootWindow(display),
					    title) == None)
			return TRUE;
		g_usleep(JTF_WAIT_DELAY_US);
	}
	return FALSE;
}

static void test_jtf_search_100k(void)
{
	GPid xvfb_pid = 0, child;
	gchar *display_name = NULL, *runtime_directory = NULL;
	gchar *trace_path = NULL;
	Display *display;
	Window main_window, playlist_window, jump_window;
	gsize trace_offset;
	guint input_count;
	gint position = -1;
	guint i;
	const KeySym query[] = { XK_n, XK_e, XK_e, XK_d, XK_l, XK_e };

	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	g_test_message("ui-case-set=%s entries=%d", ui_case_set_name(),
		       jtf_entry_count());
	launch_jtf(display_name, &main_window, &playlist_window, &child,
		   &display, &runtime_directory, &trace_path);
	(void) playlist_window;
	wait_for_playlist_length(runtime_directory);

	send_key(display, main_window, XK_j);
	jump_window = test_wait_for_window_attempts(display, "Jump to file",
						    JTF_WAIT_ATTEMPTS);
	g_assert_cmpuint(jump_window, !=, None);
	g_usleep(150000);
	trace_offset = file_size(trace_path);
	for (i = 0; i < G_N_ELEMENTS(query); i++)
	{
		send_key(display, jump_window, query[i]);
		g_usleep(15000);
	}
	wait_for_trace(trace_path,
		       "\"stage\":\"jtf.results\",\"detail\":\"count=3\"");
	input_count = count_trace_stage(trace_path, trace_offset,
					"\"stage\":\"jtf.input.end\"");
	g_assert_cmpuint(input_count, >=, G_N_ELEMENTS(query));
	g_assert_cmpuint(count_trace_stage(trace_path, trace_offset,
					   "\"stage\":\"jtf.search\""),
			 >, 0);

	{
		gchar *added = g_build_filename(runtime_directory, "added.m3u",
						NULL);
		GString *extra = g_string_new("");
		gboolean written;

		for (i = 1; i <= 5; i++)
		{
			gchar *name = g_strdup_printf(
				"xmms-wheel-needle-q%u.mp3", i);

			append_generated_entry(extra, runtime_directory, name);
			g_free(name);
		}
		written = g_file_set_contents(added, extra->str, -1, NULL);
		g_assert_true(written);
		g_string_free(extra, TRUE);
		remote_add(runtime_directory, added);
		g_free(added);
	}
	wait_for_trace(trace_path,
		       "\"stage\":\"jtf.results\",\"detail\":\"count=8\"");

	send_key(display, jump_window, XK_Down);
	g_usleep(50000);
	send_key(display, jump_window, XK_Return);
	g_assert_true(wait_for_window_gone(display, "Jump to file"));
	for (i = 0; i < JTF_WAIT_ATTEMPTS; i++)
	{
		position = remote_query(runtime_directory, "--remote-get-pos");
		if (position == JTF_TARGET_POSITION)
			break;
		g_usleep(JTF_WAIT_DELAY_US);
	}
	g_assert_cmpint(position, ==, JTF_TARGET_POSITION);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	test_terminate_child(child);
	XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
	g_free(trace_path);
	test_terminate_child(xvfb_pid);
	g_free(display_name);
}

int main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "--remote-get-pos") == 0)
	{
		printf("%d\n", xmms_remote_get_playlist_pos(0));
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--remote-get-length") == 0)
	{
		printf("%d\n", xmms_remote_get_playlist_length(0));
		return 0;
	}
	if (argc > 2 && strcmp(argv[1], "--remote-add") == 0)
	{
		GList *list = g_list_append(NULL, argv[2]);

		xmms_remote_playlist_add(0, list);
		g_list_free(list);
		return 0;
	}
	g_test_init(&argc, &argv, NULL);
	g_test_add_func(ui_case_set_representative() ?
			"/jtf-ui/search-representative-latest-sort-activate" :
			"/jtf-ui/search-100k-latest-sort-activate",
			test_jtf_search_100k);
	return g_test_run();
}
