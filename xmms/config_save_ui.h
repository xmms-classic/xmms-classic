#ifndef XMMS_CONFIG_SAVE_UI_H
#define XMMS_CONFIG_SAVE_UI_H

#include <glib.h>

typedef void (*ConfigSaveUiAction)(gpointer data);

void config_save_ui_init(void);
void config_save_ui_show_shutdown_error(const gchar *message,
					ConfigSaveUiAction retry,
					ConfigSaveUiAction exit_anyway,
					gpointer data);
void config_save_ui_close_shutdown_error(void);

#endif
