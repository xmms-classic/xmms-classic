#include "replaygain-tags.h"

#include <math.h>
#include <string.h>

static const char *skip_space(const char *text)
{
	while (g_ascii_isspace((guchar)*text))
		text++;
	return text;
}

static gboolean only_space(const char *text)
{
	return *skip_space(text) == '\0';
}

gboolean replaygain_parse_gain(const char *text, gdouble *gain_db)
{
	const char *start;
	char *end = NULL;
	gdouble value;

	if (!text)
		return FALSE;
	start = skip_space(text);
	if (!*start)
		return FALSE;
	value = g_ascii_strtod(start, &end);
	if (end == start || !isfinite(value))
		return FALSE;
	end = (char *) skip_space(end);
	if (g_ascii_strncasecmp(end, "db", 2) == 0)
	{
		if (!only_space(end + 2))
			return FALSE;
	}
	else if (*end)
		return FALSE;
	if (gain_db)
		*gain_db = value;
	return TRUE;
}

gboolean replaygain_parse_peak(const char *text, gdouble *peak)
{
	const char *start;
	char *end = NULL;
	gdouble value;

	if (!text)
		return FALSE;
	start = skip_space(text);
	if (!*start)
		return FALSE;
	value = g_ascii_strtod(start, &end);
	if (end == start || !isfinite(value) || value <= 0.0)
		return FALSE;
	if (!only_space(end))
		return FALSE;
	if (peak)
		*peak = value;
	return TRUE;
}
