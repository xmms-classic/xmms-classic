#ifndef SANTA_DJ_DIALOGS_H
#define SANTA_DJ_DIALOGS_H

#include <glib.h>

void santa_dj_preferences_init(void);
void santa_dj_preferences_shutdown(void);
gboolean santa_dj_pipe_enabled(void);
gboolean santa_dj_strobe_enabled(void);
gboolean santa_dj_keep_awake_enabled(void);
void santa_dj_show_configure(void);
void santa_dj_show_about(void);

#endif
