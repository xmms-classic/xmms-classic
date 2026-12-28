#ifndef XMMS_CONTROL_SERVER_UTIL_H
#define XMMS_CONTROL_SERVER_UTIL_H

#include <string.h>

#include "libxmms/ctrlproto.h"

static inline GByteArray *xmms_ctrl_status_payload(gboolean ok)
{
	XmmsCtrlStatus status = { ok ? 1 : 0, 0 };
	GByteArray *reply = g_byte_array_new();

	g_byte_array_append(reply, (const guint8 *) &status, sizeof (status));
	return reply;
}

static inline gboolean xmms_ctrl_read_fixed(gconstpointer data, guint32 length,
					    gpointer out, gsize size)
{
	if (!data || length < size)
		return FALSE;
	memcpy(out, data, size);
	return TRUE;
}

static inline const gchar *xmms_ctrl_next_string(gconstpointer data,
						 guint32 length,
						 guint32 *offset)
{
	const gchar *start;
	const gchar *nul;
	guint32 left;

	if (!data || *offset >= length)
		return NULL;
	start = (const gchar *) data + *offset;
	left = length - *offset;
	nul = memchr(start, '\0', left);
	if (!nul)
		return NULL;
	*offset += (guint32) (nul - start) + 1;
	return start;
}

#endif
