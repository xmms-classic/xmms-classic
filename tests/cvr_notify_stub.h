#ifndef CVR_NOTIFY_STUB_H
#define CVR_NOTIFY_STUB_H

#include <glib.h>

#include "xmms/playlist_notify.h"

void cvr_test_notify_reset(void);
void cvr_test_playlist_set_current(const gchar *filename, const gchar *title);
void cvr_test_playlist_clear(void);
void cvr_test_emit_metadata(guint64 playback_id, const gchar *filename,
			    const gchar *title);
void cvr_test_emit_metadata_clear(void);
void cvr_test_emit_position(guint64 playback_id, gint time_ms);
void cvr_test_emit_list(void);
void cvr_test_emit_state(gboolean shuffle, gboolean repeat, gboolean advance);
guint cvr_test_listener_count_list(void);
guint cvr_test_listener_count_metadata(void);
guint cvr_test_listener_count_position(void);
guint cvr_test_listener_count_state(void);

#endif
