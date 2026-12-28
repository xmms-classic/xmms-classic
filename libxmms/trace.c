#include "trace.h"

#include <glib/gstdio.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string.h>
#include <unistd.h>

/* State is cached on first use so the disabled path stays a flag read:
 * no environment lookup, mutex, or I/O happens when tracing is off. */
static gint trace_state = -1; /* -1 unknown, 0 disabled, 1 enabled */
static gchar *trace_correlation;
static gchar *trace_path;
static int trace_fd = -1;
static GMutex trace_lock;

static gboolean truthy(const gchar *value)
{
	return value && *value &&
	       g_ascii_strcasecmp(value, "0") != 0 &&
	       g_ascii_strcasecmp(value, "false") != 0 &&
	       g_ascii_strcasecmp(value, "off") != 0 &&
	       g_ascii_strcasecmp(value, "no") != 0;
}

static int open_trace(const gchar *path)
{
	struct stat st;
	int fd;

	if (path && *path)
	{
		trace_path = g_strdup(path);
		fd = g_open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC |
			    O_NOFOLLOW | O_NONBLOCK, 0600);
	}
	else
	{
		trace_path = g_build_filename(g_get_tmp_dir(), "xmms-trace-XXXXXX", NULL);
		fd = g_mkstemp_full(trace_path, O_RDWR | O_APPEND | O_CLOEXEC, 0600);
	}
	if (fd < 0)
		return -1;
	/* Refuse pre-existing links and force owner-only access so a
	 * hostile temporary directory cannot read or redirect traces. */
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
	    st.st_uid != geteuid() || st.st_nlink != 1 ||
	    fchmod(fd, 0600) != 0)
	{
		close(fd);
		return -1;
	}
	return fd;
}

static void trace_init(void)
{
	const gchar *value = g_getenv("XMMS_TRACE");
	const gchar *inherited;

	if (!truthy(value))
	{
		g_atomic_int_set(&trace_state, 0);
		return;
	}

	inherited = g_getenv("XMMS_TRACE_CORRELATION");
	trace_correlation = inherited && *inherited ?
		g_strdup(inherited) : xmms_trace_new_correlation();
	trace_fd = open_trace(g_getenv("XMMS_TRACE_FILE"));
	g_atomic_int_set(&trace_state, 1);
}

gboolean xmms_trace_enabled(void)
{
	if (g_atomic_int_get(&trace_state) < 0)
	{
		static gsize once = 0;

		if (g_once_init_enter(&once))
		{
			trace_init();
			g_once_init_leave(&once, 1);
		}
	}
	return g_atomic_int_get(&trace_state) == 1;
}

const gchar *xmms_trace_correlation(void)
{
	if (!xmms_trace_enabled())
		return NULL;
	return trace_correlation;
}

void xmms_trace_set_correlation(gchar *correlation)
{
	if (!xmms_trace_enabled())
	{
		g_free(correlation);
		return;
	}
	g_mutex_lock(&trace_lock);
	g_free(trace_correlation);
	trace_correlation = correlation;
	g_mutex_unlock(&trace_lock);
}

const gchar *xmms_trace_file(void)
{
	if (!xmms_trace_enabled())
		return NULL;
	return trace_path;
}

gchar *xmms_trace_new_correlation(void)
{
	static gint sequence;

	return g_strdup_printf("%d-%lld-%d",
			       getpid(), (long long) g_get_monotonic_time(),
			       g_atomic_int_add(&sequence, 1));
}

/* Details are numeric or fixed stage names, but escape anyway so a
 * stray byte cannot break the JSON line. */
static void append_escaped(GString *out, const gchar *text)
{
	const gchar *p;

	for (p = text; p && *p; p++)
	{
		if (*p == '"' || *p == '\\')
			g_string_append_c(out, '\\');
		if ((guchar) *p < 0x20)
			g_string_append_printf(out, "\\u%04x", (guint) *p);
		else
			g_string_append_c(out, *p);
	}
}

/* Tracing must never break the player, so swallow write errors. */
static void write_all_locked(const gchar *buffer, gsize length)
{
	gssize written;

	while (length && trace_fd >= 0)
	{
		written = write(trace_fd, buffer, length);
		if (written < 0 && errno == EINTR)
			continue;
		if (written <= 0)
			return;
		buffer += written;
		length -= written;
	}
}

void xmms_trace_stage(const gchar *stage, const gchar *detail)
{
	GString *line;

	if (!stage || !xmms_trace_enabled())
		return;
	line = g_string_new(NULL);
	g_string_append_printf(line,
			       "{\"ts\":%lld"
			       ",\"wall\":%lld"
			       ",\"pid\":%d,\"proc\":\"%s\",\"corr\":\"",
			       (long long) g_get_monotonic_time(),
			       (long long) g_get_real_time() / G_USEC_PER_SEC,
			       getpid(),
			       program_invocation_short_name);
	g_mutex_lock(&trace_lock);
	append_escaped(line, trace_correlation ? trace_correlation : "");
	g_string_append(line, "\",\"stage\":\"");
	append_escaped(line, stage);
	g_string_append(line, "\"");
	if (detail && *detail)
	{
		g_string_append(line, ",\"detail\":\"");
		append_escaped(line, detail);
		g_string_append(line, "\"");
	}
	g_string_append(line, "}\n");

	write_all_locked(line->str, line->len);
	g_mutex_unlock(&trace_lock);
	g_string_free(line, TRUE);
}

void xmms_trace_stage_waited(const gchar *stage, gint64 started)
{
	gchar detail[64];

	if (!xmms_trace_enabled())
		return;
	g_snprintf(detail, sizeof (detail),
		   "waited_us=%" G_GINT64_FORMAT,
		   g_get_monotonic_time() - started);
	xmms_trace_stage(stage, detail);
}

const gchar *xmms_trace_stall_class(gint64 waited_us)
{
	if (waited_us > 100000)
		return "severe";
	if (waited_us > 50000)
		return "significant";
	if (waited_us > 16000)
		return "investigate";
	if (waited_us > 8000)
		return "warn";
	return "ok";
}

gint64 xmms_trace_span_begin(const gchar *stage, const gchar *detail)
{
	gchar *begin;

	if (!stage || !xmms_trace_enabled())
		return 0;
	begin = g_strconcat(stage, ".begin", NULL);
	xmms_trace_stage(begin, detail);
	g_free(begin);
	return g_get_monotonic_time();
}

void xmms_trace_span_end_waited(const gchar *stage, gint64 waited_us)
{
	gchar *end;
	gchar detail[96];

	if (!stage || !xmms_trace_enabled())
		return;
	g_snprintf(detail, sizeof (detail),
		   "waited_us=%lld,stall=%s", (long long) waited_us,
		   xmms_trace_stall_class(waited_us));
	end = g_strconcat(stage, ".end", NULL);
	xmms_trace_stage(end, detail);
	g_free(end);
}

void xmms_trace_span_end(const gchar *stage, gint64 started)
{
	if (!started)
		return;
	xmms_trace_span_end_waited(stage, g_get_monotonic_time() - started);
}
