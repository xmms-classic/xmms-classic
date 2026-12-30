#ifndef WMX_FAKE_TEST_H
#define WMX_FAKE_TEST_H

#include <glib.h>
#include <string.h>

#include "../libxmms/ctrlproto.h"
#include "wmx-fake-server.h"

typedef gboolean (*WmxFakePredicate)(WmxFakeServer *fake);

static inline gboolean wmx_fake_wait(WmxFakePredicate predicate,
				     WmxFakeServer *fake, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (g_get_monotonic_time() < deadline)
	{
		if (predicate(fake))
			return TRUE;
		g_usleep(5000);
	}
	return predicate(fake);
}

static inline gboolean wmx_fake_check_order(WmxFakeServer *fake,
					    const guint16 *accepted,
					    guint accepted_count,
					    const guint16 *expected,
					    guint expected_count)
{
	guint16 seen[16];
	guint seen_count = 0;
	guint index;

	for (index = 0; index < wmx_fake_server_command_count(fake); index++)
	{
		guint16 command;
		gint value;
		gchar *text = NULL;
		guint i;
		gboolean match = FALSE;

		g_assert_true(wmx_fake_server_command_at(fake, index, &command,
							 &value, &text));
		g_free(text);
		for (i = 0; i < accepted_count; i++)
		{
			if (command == accepted[i])
			{
				match = TRUE;
				break;
			}
		}
		if (!match)
			continue;
		g_assert_cmpuint(seen_count, <, G_N_ELEMENTS(seen));
		seen[seen_count++] = command;
	}
	if (seen_count != expected_count)
		return FALSE;
	return memcmp(seen, expected, expected_count * sizeof (seen[0])) == 0;
}

#endif
