#ifndef XMMS_INPUT_REPLAYGAIN_TAGS_H
#define XMMS_INPUT_REPLAYGAIN_TAGS_H

#include <glib.h>

gboolean replaygain_parse_gain(const char *text, gdouble *gain_db);
gboolean replaygain_parse_peak(const char *text, gdouble *peak);

#endif
