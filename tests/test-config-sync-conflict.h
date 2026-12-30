#ifndef XMMS_TEST_CONFIG_SYNC_CONFLICT_H
#define XMMS_TEST_CONFIG_SYNC_CONFLICT_H

#include <glib.h>

void config_sync_debug_capture_init(void);
void config_sync_debug_capture_finish(void);
void config_sync_clear_captured_debug(void);
gboolean config_sync_saw_captured_debug(const gchar *needle);
void register_config_sync_conflict_tests(void);

#endif
