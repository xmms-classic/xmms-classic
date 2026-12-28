/*  Focused tests for the opt-in trace module. Scenarios run in trap
 *  subprocesses because the module caches its state per process. */
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

#include "../libxmms/trace.h"

static gchar *private_dir;

static const gchar *scenarios[] = {
	"/trace/disabled-by-default",
	"/trace/enabled-writes-jsonl",
	"/trace/correlation-inherited",
	"/trace/correlation-generated",
	"/trace/new-correlation-unique",
	"/trace/file-defaults-to-tmp",
	"/trace/span-stall-classes",
	"/trace/unwritable-file",
};

static void reset_environment(void)
{
	g_unsetenv("XMMS_TRACE");
	g_unsetenv("XMMS_TRACE_FILE");
	g_unsetenv("XMMS_TRACE_CORRELATION");
}

static void disabled_by_default(void)
{
	gchar *default_path;
	gchar *stage_path;
	gboolean exists;

	g_assert_false(xmms_trace_enabled());
	g_assert_null(xmms_trace_correlation());
	/* A stage call while disabled must not create the default file. */
	xmms_trace_stage("test.disabled", NULL);
	default_path = g_strdup_printf("%s%cxmms-trace-%d.jsonl",
				       g_get_tmp_dir(), G_DIR_SEPARATOR,
				       getpid());
	exists = g_file_test(default_path, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
	stage_path = g_strdup_printf("%s%cexplicit.jsonl", private_dir,
				     G_DIR_SEPARATOR);
	g_setenv("XMMS_TRACE_FILE", stage_path, TRUE);
	/* Still cached as disabled from the first call above. */
	g_assert_false(xmms_trace_enabled());
	exists = g_file_test(stage_path, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
	g_free(default_path);
	g_free(stage_path);
}

static gint64 field_value(const gchar *line, const gchar *field)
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

static void enabled_writes_jsonl(void)
{
	gchar *path;
	gchar *contents;
	gchar **lines;
	gint64 previous = -1;
	gint64 process_id = getpid();
	gboolean exists;
	gboolean read_ok;
	guint i;
	guint stage_lines = 0;

	path = g_strdup_printf("%s%ctrace.jsonl", private_dir, G_DIR_SEPARATOR);
	g_setenv("XMMS_TRACE", "1", TRUE);
	g_setenv("XMMS_TRACE_FILE", path, TRUE);
	g_assert_true(xmms_trace_enabled());
	g_assert_nonnull(xmms_trace_correlation());
	xmms_trace_stage("test.one", "42");
	xmms_trace_stage("test.two", NULL);
	xmms_trace_stage("test.\"quoted\"", "back\\slash");
	exists = g_file_test(path, G_FILE_TEST_EXISTS);
	g_assert_true(exists);
	read_ok = g_file_get_contents(path, &contents, NULL, NULL);
	g_assert_true(read_ok);
	g_assert_nonnull(contents);
	lines = g_strsplit(contents, "\n", 0);
	for (i = 0; lines[i] && *lines[i]; i++)
	{
		gint64 ts = field_value(lines[i], "ts");
		gint64 wall = field_value(lines[i], "wall");
		gint64 pid = field_value(lines[i], "pid");

		g_assert_nonnull(strstr(lines[i], "\"stage\":\"test."));
		g_assert_nonnull(strstr(lines[i], "\"proc\":\""));
		g_assert_nonnull(strstr(lines[i], "\"corr\":\""));
		g_assert_cmpint(ts, >=, 0);
		g_assert_cmpint(wall, >=, 0);
		g_assert_cmpint(pid, ==, process_id);
		g_assert_cmpint(ts, >=, previous);
		previous = ts;
		stage_lines++;
	}
	g_assert_cmpuint(stage_lines, ==, 3);
	g_assert_nonnull(strstr(lines[0], "\"stage\":\"test.one\""));
	g_assert_nonnull(strstr(lines[0], "\"detail\":\"42\""));
	g_assert_null(strstr(lines[1], "\"detail\""));
	g_assert_nonnull(strstr(lines[2],
			       "\"stage\":\"test.\\\"quoted\\\"\""));
	g_assert_nonnull(strstr(lines[2], "\"detail\":\"back\\\\slash\""));
	g_strfreev(lines);
	g_free(contents);
	g_free(path);
}

static void correlation_inherited(void)
{
	g_setenv("XMMS_TRACE", "1", TRUE);
	g_setenv("XMMS_TRACE_CORRELATION", "1234-999", TRUE);
	g_assert_cmpstr(xmms_trace_correlation(), ==, "1234-999");
}

static void correlation_generated(void)
{
	const gchar *correlation;
	const gchar *dash;
	gint64 stamp;

	g_setenv("XMMS_TRACE", "1", TRUE);
	g_assert_true(xmms_trace_enabled());
	correlation = xmms_trace_correlation();
	g_assert_nonnull(correlation);
	dash = strchr(correlation, '-');
	g_assert_nonnull(dash);
	g_assert_cmpint(dash - correlation, >, 0);
	stamp = g_ascii_strtoll(dash + 1, NULL, 10);
	/* Monotonic microseconds: within a day of process start. */
	g_assert_cmpint(stamp, >, 0);
}

static void new_correlation_unique(void)
{
	gchar *first = xmms_trace_new_correlation();
	gchar *second = xmms_trace_new_correlation();

	g_assert_cmpstr(first, !=, second);
	g_free(first);
	g_free(second);
}

static void file_defaults_to_tmp(void)
{
	GStatBuf st;
	const gchar *path;
	const gchar *tmp;
	gboolean in_tmp;
	gint rc;

	g_setenv("XMMS_TRACE", "1", TRUE);
	g_assert_true(xmms_trace_enabled());
	xmms_trace_stage("test.default-file", NULL);
	path = xmms_trace_file();
	tmp = g_get_tmp_dir();
	in_tmp = g_str_has_prefix(path, tmp);
	g_assert_true(in_tmp);
	rc = g_stat(path, &st);
	g_assert_cmpint(rc, ==, 0);
	g_assert_cmpint(st.st_mode & 0777, ==, 0600);
	g_assert_cmpint(st.st_size, >, 0);
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void span_stall_classes(void)
{
	gchar *path;
	gchar *contents;
	gboolean read;

	path = g_strdup_printf("%s%cspan.jsonl", private_dir,
			       G_DIR_SEPARATOR);
	g_setenv("XMMS_TRACE", "1", TRUE);
	g_setenv("XMMS_TRACE_FILE", path, TRUE);
	g_assert_true(xmms_trace_enabled());
	xmms_trace_span_end_waited("test.span.ok", 0);
	xmms_trace_span_end_waited("test.span.warn", 9000);
	xmms_trace_span_end_waited("test.span.investigate", 20000);
	xmms_trace_span_end_waited("test.span.significant", 60000);
	xmms_trace_span_end_waited("test.span.severe", 110000);
	read = g_file_get_contents(path, &contents, NULL, NULL);
	g_assert_true(read);
	g_assert_nonnull(strstr(contents,
		"\"stage\":\"test.span.ok.end\""));
	g_assert_nonnull(strstr(contents,
		"waited_us=0,stall=ok"));
	g_assert_nonnull(strstr(contents,
		"\"stage\":\"test.span.warn.end\""));
	g_assert_nonnull(strstr(contents,
		"waited_us=9000,stall=warn"));
	g_assert_nonnull(strstr(contents,
		"\"stage\":\"test.span.investigate.end\""));
	g_assert_nonnull(strstr(contents,
		"waited_us=20000,stall=investigate"));
	g_assert_nonnull(strstr(contents,
		"\"stage\":\"test.span.significant.end\""));
	g_assert_nonnull(strstr(contents,
		"waited_us=60000,stall=significant"));
	g_assert_nonnull(strstr(contents,
		"\"stage\":\"test.span.severe.end\""));
	g_assert_nonnull(strstr(contents,
		"waited_us=110000,stall=severe"));
	g_free(contents);
	g_free(path);
}

static void unwritable_file_is_silent(void)
{
	gchar *dir_path;
	gchar *path;
	gint rc;
	gboolean exists;

	g_setenv("XMMS_TRACE", "1", TRUE);
	dir_path = g_strdup_printf("%s%cnot-a-dir", private_dir,
				   G_DIR_SEPARATOR);
	path = g_build_filename(private_dir, "target", NULL);
	rc = symlink(path, dir_path);
	g_assert_cmpint(rc, ==, 0);
	g_setenv("XMMS_TRACE_FILE", dir_path, TRUE);
	xmms_trace_stage("test.unwritable", NULL);
	exists = g_file_test(path, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
	g_assert_cmpint(g_remove(dir_path), ==, 0);
	g_free(dir_path);
	g_free(path);
}

static void run_scenario(gconstpointer data)
{
	const gchar *path = data;

	reset_environment();
	g_setenv("TMPDIR", private_dir, TRUE);
	if (strcmp(path, "/trace/disabled-by-default") == 0)
		disabled_by_default();
	else if (strcmp(path, "/trace/enabled-writes-jsonl") == 0)
		enabled_writes_jsonl();
	else if (strcmp(path, "/trace/correlation-inherited") == 0)
		correlation_inherited();
	else if (strcmp(path, "/trace/correlation-generated") == 0)
		correlation_generated();
	else if (strcmp(path, "/trace/new-correlation-unique") == 0)
		new_correlation_unique();
	else if (strcmp(path, "/trace/file-defaults-to-tmp") == 0)
		file_defaults_to_tmp();
	else if (strcmp(path, "/trace/span-stall-classes") == 0)
		span_stall_classes();
	else if (strcmp(path, "/trace/unwritable-file") == 0)
		unwritable_file_is_silent();
}

/* The module caches its state per process, so every scenario runs in a
 * trap subprocess with a fresh environment. */
static void scenario_entry(gconstpointer data)
{
	if (g_test_subprocess())
	{
		run_scenario(data);
		return;
	}
	g_test_trap_subprocess(NULL, 0, 0);
	g_test_trap_assert_passed();
}

int main(int argc, char **argv)
{
	gchar *template;
	guint i;

	template = g_strdup_printf("%s%cxmms-trace-test-XXXXXX",
				   g_get_tmp_dir(), G_DIR_SEPARATOR);
	private_dir = mkdtemp(template);
	g_assert_nonnull(private_dir);
	private_dir = g_strdup(private_dir);
	g_free(template);
	g_test_init(&argc, &argv, NULL);
	for (i = 0; i < G_N_ELEMENTS(scenarios); i++)
	{
		gchar *scenario = g_strdup(scenarios[i]);

		g_test_add_data_func_full(scenario, scenario, scenario_entry,
					  g_free);
	}
	return g_test_run();
}
