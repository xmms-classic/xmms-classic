/*  Cross-process trace of the Options -> Preferences interaction: the
 *  real core and the real xmms-prefs client on a private Xvfb display
 *  with tracing on. Stage presence, correlation continuity, and
 *  ordering are asserted; timing is never asserted. */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "libxmms/xmmsctrl.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define TRACE_WAIT_ATTEMPTS 750
#define PREF_WAIT_ATTEMPTS 500
#define PREF_WAIT_DELAY_US 20000

static gchar *runtime_directory;
static gchar *trace_path;

static gint64 field_number(const gchar *line, const gchar *field)
{
	gchar *needle;
	const gchar *found;
	gsize length;
	gchar *end;
	gint64 value;

	needle = g_strdup_printf("\"%s\":", field);
	length = strlen(needle);
	found = strstr(line, needle);
	g_free(needle);
	if (!found)
		return -1;
	found += length;
	value = g_ascii_strtoll(found, &end, 10);
	return end == found ? -1 : value;
}

static gchar *field_string(const gchar *line, const gchar *field)
{
	gchar *needle;
	const gchar *found;
	const gchar *end;
	gsize length;

	needle = g_strdup_printf("\"%s\":\"", field);
	length = strlen(needle);
	found = strstr(line, needle);
	g_free(needle);
	if (!found)
		return NULL;
	found += length;
	end = strchr(found, '"');
	if (!end)
		return NULL;
	return g_strndup(found, end - found);
}

static gchar *find_stage_line(const gchar *stage, guint nth)
{
	gchar *contents = NULL;
	gchar **lines;
	gchar *needle;
	guint i;
	gchar *result = NULL;

	if (!g_file_test(trace_path, G_FILE_TEST_EXISTS))
		return NULL;
	if (!g_file_get_contents(trace_path, &contents, NULL, NULL))
		return NULL;
	needle = g_strdup_printf("\"stage\":\"%s\"", stage);
	lines = g_strsplit(contents, "\n", 0);
	for (i = 0; lines[i] && *lines[i]; i++)
	{
		if (strstr(lines[i], needle))
		{
			if (nth == 1)
			{
				result = g_strdup(lines[i]);
				break;
			}
			nth--;
		}
	}
	g_strfreev(lines);
	g_free(contents);
	g_free(needle);
	return result;
}

static guint count_stage(const gchar *stage)
{
	guint count = 0;
	guint nth;

	for (nth = 1; ; nth++)
	{
		gchar *line = find_stage_line(stage, nth);

		if (!line)
			break;
		g_free(line);
		count++;
	}
	return count;
}

static gboolean wait_for_stage(const gchar *stage, guint nth)
{
	guint attempt;

	for (attempt = 0; attempt < TRACE_WAIT_ATTEMPTS; attempt++)
	{
		gchar *line = find_stage_line(stage, nth);

		if (line)
		{
			g_free(line);
			return TRUE;
		}
		g_usleep(20000);
	}
	return FALSE;
}

static Window wait_prefs_window(Display *display)
{
	return test_wait_for_window_attempts(display, "Preferences",
					     PREF_WAIT_ATTEMPTS);
}

static Window wait_prefs_window_gone(Display *display)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < PREF_WAIT_ATTEMPTS; attempt++)
	{
		window = test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Preferences");
		if (window == None)
			return None;
		g_usleep(PREF_WAIT_DELAY_US);
	}
	return window;
}

static void send_wm_close(Display *display, Window window)
{
	Atom protocols = XInternAtom(display, "WM_PROTOCOLS", False);
	Atom delete_window = XInternAtom(display, "WM_DELETE_WINDOW", False);
	XEvent event;

	memset(&event, 0, sizeof (event));
	event.xclient.type = ClientMessage;
	event.xclient.window = window;
	event.xclient.message_type = protocols;
	event.xclient.format = 32;
	event.xclient.data.l[0] = (long) delete_window;
	event.xclient.data.l[1] = CurrentTime;
	XSendEvent(display, window, False, NoEventMask, &event);
	XSync(display, False);
}

static void send_key(Display *display, Window window, KeySym keysym)
{
	KeyCode code = XKeysymToKeycode(display, keysym);

	g_assert_cmpuint(code, !=, 0);
	XSetInputFocus(display, window, RevertToParent, CurrentTime);
	XSync(display, False);
	g_usleep(50000);
	g_assert_true(XTestFakeKeyEvent(display, code, True, CurrentTime));
	g_assert_true(XTestFakeKeyEvent(display, code, False, CurrentTime));
	XSync(display, False);
}

static gboolean disk_write_between(gint64 start_ts, gint64 end_ts)
{
	guint nth;
	gchar *contents = NULL;
	gchar **lines;
	gboolean found = FALSE;

	if (!g_file_get_contents(trace_path, &contents, NULL, NULL))
		return FALSE;
	lines = g_strsplit(contents, "\n", 0);
	for (nth = 0; lines[nth] && *lines[nth]; nth++)
	{
		gint64 ts;

		if (!strstr(lines[nth], "\"stage\":\"config.disk-write.end\""))
			continue;
		ts = field_number(lines[nth], "ts");
		if (ts >= start_ts && ts <= end_ts)
			found = TRUE;
	}
	g_strfreev(lines);
	g_free(contents);
	return found;
}

static void assert_stage_correlation(const gchar *stage, guint nth,
				     const gchar *correlation)
{
	gchar *line = find_stage_line(stage, nth);
	gchar *corr;

	g_assert_nonnull(line);
	if (!correlation)
	{
		g_free(line);
		return;
	}
	corr = field_string(line, "corr");
	g_assert_nonnull(corr);
	g_assert_cmpstr(corr, ==, correlation);
	g_free(corr);
	g_free(line);
}

static gint64 stage_timestamp(const gchar *stage, guint nth)
{
	gchar *line = find_stage_line(stage, nth);
	gint64 ts;

	g_assert_nonnull(line);
	ts = field_number(line, "ts");
	g_assert_cmpint(ts, >=, 0);
	g_free(line);
	return ts;
}

static void assert_prefs_startup_chain(const gchar *correlation, guint nth)
{
	g_assert_true(wait_for_stage("prefs.first-frame", nth));
	assert_stage_correlation("prefs.start", nth, correlation);
	assert_stage_correlation("prefs.gtk-init.end", nth, correlation);
	assert_stage_correlation("prefs.core-ping.end", nth, correlation);
	assert_stage_correlation("ipc.register", nth, correlation);
	assert_stage_correlation("prefs.plugin-lists.end", nth, correlation);
	assert_stage_correlation("prefs.window-build.end", nth, correlation);
	assert_stage_correlation("prefs.mapped", nth, correlation);
	assert_stage_correlation("prefs.first-frame", nth, correlation);
	assert_stage_correlation("prefs.present-requested", nth,
				 correlation);
	g_assert_cmpint(stage_timestamp("interaction.begin", nth), <=,
			stage_timestamp("prefs.start", nth));
	g_assert_cmpint(stage_timestamp("prefs.mapped", nth), <=,
			stage_timestamp("prefs.first-frame", nth));
}

/* Trigger one open, verify the traced chain, return the correlation.
 * interaction_nth counts all inputs; spawn_nth counts prefs spawns. */static gchar *open_prefs_and_verify(Display *display, guint interaction_nth,
				    guint spawn_nth)
{
	gchar *line;
	gchar *correlation;
	Window window;

	g_assert_true(wait_for_stage("interaction.begin", interaction_nth));
	line = find_stage_line("interaction.begin", interaction_nth);
	g_assert_nonnull(line);
	correlation = field_string(line, "corr");
	g_free(line);
	g_assert_nonnull(correlation);
	g_assert_true(wait_for_stage("core.spawn", spawn_nth));
	assert_stage_correlation("core.spawn", spawn_nth, correlation);
	assert_prefs_startup_chain(correlation, spawn_nth);
	window = wait_prefs_window(display);
	g_assert_cmpuint(window, !=, None);
	return correlation;
}

static void wait_for_startup_write_quiet(void)
{
	guint previous = count_stage("config.disk-write.end");
	guint stable = 0;
	guint attempt;

	for (attempt = 0; attempt < 500 && stable < 100; attempt++)
	{
		guint current = count_stage("config.disk-write.end");

		if (current == previous)
			stable++;
		else
		{
			previous = current;
			stable = 0;
		}
		g_usleep(20000);
	}
}

static void test_prefs_interaction_trace(void)
{
	const gchar *core_arguments[] = { XMMS_BINARY, NULL };
	gchar *display_name = NULL;
	Display *display;
	GPid xvfb = 0;
	GPid core = 0;
	gchar *cold_correlation;
	gchar *warm_correlation;
	gchar *log_path;
	guint config_sets_before;

	test_write_config(runtime_directory,
			  "[xmms]\nplaylist_visible=FALSE\n"
			  "equalizer_visible=FALSE\n");
	g_setenv("GDK_BACKEND", "x11", TRUE);

	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	log_path = g_build_filename(runtime_directory, "xmms.log", NULL);
	test_spawn_on_display(display_name, core_arguments,
			      "XMMS_TRACE", "1",
			      "XMMS_TRACE_FILE", trace_path, log_path, &core);
	g_assert_cmpuint(test_wait_for_window(display, "XMMS"), !=, None);
	wait_for_startup_write_quiet();
	config_sets_before = count_stage("config.set");

	/* Cold open: the first Preferences interaction after core start. */
	xmms_remote_show_prefs_box(0);
	cold_correlation = open_prefs_and_verify(display, 1, 1);

	/* Already open: no spawn, and the request is its own interaction. */
	xmms_remote_show_prefs_box(0);
	g_assert_true(wait_for_stage("core.prefs-already-open", 1));
	assert_stage_correlation("interaction.begin", 2, NULL);
	{
		gchar *second = find_stage_line("interaction.begin", 2);
		gchar *corr = field_string(second, "corr");

		g_assert_nonnull(corr);
		g_assert_cmpstr(corr, !=, cold_correlation);
		g_free(corr);
		g_free(second);
	}
	g_assert_cmpuint(count_stage("core.spawn"), ==, 1);
	g_assert_cmpuint(count_stage("prefs.start"), ==, 1);
	g_assert_cmpuint(wait_prefs_window(display), !=, None);

	/* Cancel through the window manager close. */
	{
		gint64 begin_ts = stage_timestamp("interaction.begin", 1);
		gchar *line;

		send_wm_close(display, wait_prefs_window(display));
		g_assert_true(wait_for_stage("prefs.exit", 1));
		g_assert_cmpuint(wait_prefs_window_gone(display), ==, None);
		line = find_stage_line("prefs.cancel", 1);
		g_assert_nonnull(line);
		g_assert_nonnull(strstr(line, "source=close-request"));
		g_free(line);
		g_assert_false(disk_write_between(begin_ts,
						  stage_timestamp(
							  "prefs.exit", 1)));
	}

	/* Warm open: another full interaction with a fresh correlation.
	 * The already-open request above counts as its own interaction,
	 * so this is interaction 3 and the third prefs startup. */
	xmms_remote_show_prefs_box(0);
	warm_correlation = open_prefs_and_verify(display, 3, 2);
	g_assert_cmpstr(warm_correlation, !=, cold_correlation);
	assert_prefs_startup_chain(warm_correlation, 2);

	/* Escape cancels the warm session. */
	{
		gint64 begin_ts = stage_timestamp("interaction.begin", 3);
		gchar *line;

		send_key(display, wait_prefs_window(display), XK_Escape);
		g_assert_true(wait_for_stage("prefs.exit", 2));
		g_assert_cmpuint(wait_prefs_window_gone(display), ==, None);
		line = find_stage_line("prefs.cancel", 2);
		g_assert_nonnull(line);
		g_assert_nonnull(strstr(line, "source=escape"));
		g_free(line);
		g_assert_false(disk_write_between(begin_ts,
						  stage_timestamp(
							  "prefs.exit", 2)));
	}

	/* Unchanged OK: Return activates the default OK button, the
	 * client sends its batch, and the core writes nothing. */
	xmms_remote_show_prefs_box(0);
	open_prefs_and_verify(display, 4, 3);
	send_key(display, wait_prefs_window(display), XK_Return);
	g_assert_true(wait_for_stage("prefs.ok", 1));
	g_assert_true(wait_for_stage("prefs.apply.end", 1));
	g_assert_true(wait_for_stage("prefs.exit", 3));
	g_assert_cmpuint(wait_prefs_window_gone(display), ==, None);
	/* Unchanged OK: the core skips the deferred flush and the write. */
	g_assert_cmpuint(count_stage("config.set"), >, config_sets_before);
	g_assert_false(disk_write_between(
			       stage_timestamp("prefs.ok", 1),
			       stage_timestamp("prefs.exit", 3)));
	g_assert_cmpuint(count_stage("config.flush.end"), ==, 0);

	test_terminate_child(core);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(display_name);
	g_free(cold_correlation);
	g_free(warm_correlation);
	test_terminate_child(xvfb);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

int main(int argc, char **argv)
{
	gchar template[] = "/tmp/xmms-prefs-trace-XXXXXX";

	/* Same pattern as test-prefs-launch: seed the runtime directory
	 * from a literal template, then point HOME, TMPDIR, and the XDG
	 * and XMMS_USER_DIR paths at it. Nothing may call g_get_tmp_dir()
	 * before the TMPDIR override, or GLib caches the old value and
	 * the remote helper would connect to the wrong socket. */
	runtime_directory = mkdtemp(template);
	g_assert_nonnull(runtime_directory);
	runtime_directory = g_strdup(runtime_directory);
	trace_path = g_build_filename(runtime_directory, "trace.jsonl", NULL);
	g_setenv("HOME", runtime_directory, TRUE);
	g_setenv("TMPDIR", runtime_directory, TRUE);
	g_setenv("XDG_CONFIG_HOME", runtime_directory, TRUE);
	g_setenv("XDG_CACHE_HOME", runtime_directory, TRUE);
	g_setenv("XMMS_USER_DIR", runtime_directory, TRUE);

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/prefstrace/interaction", test_prefs_interaction_trace);
	return g_test_run();
}
