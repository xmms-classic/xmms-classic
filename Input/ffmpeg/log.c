#include "input.h"

#include <stdarg.h>
#include <libavutil/log.h>

static GOnce log_once = G_ONCE_INIT;

static const char *log_level_name(int level)
{
	if (level <= AV_LOG_ERROR)
		return "error";
	if (level <= AV_LOG_WARNING)
		return "warning";
	if (level <= AV_LOG_INFO)
		return "info";
	return "debug";
}

static void log_callback(void *avcl, int level, const char *fmt, va_list vl)
{
	char line[1024];
	int print_prefix = 1;
	int length = av_log_format_line2(avcl, level, fmt, vl, line,
					 sizeof line, &print_prefix);

	if (length < 0)
		return;
	if ((gsize) length >= sizeof line)
		length = sizeof line - 1;
	while (length > 0 && (line[length - 1] == '\n' ||
			      line[length - 1] == '\r'))
		line[--length] = '\0';
	if (length > 0)
		g_debug("ffmpeg %s: %s", log_level_name(level), line);
}

static gpointer install_log_callback(gpointer data)
{
	(void) data;
	av_log_set_callback(log_callback);
	return NULL;
}

void ff_log_init(void)
{
	g_once(&log_once, install_log_callback, NULL);
}
