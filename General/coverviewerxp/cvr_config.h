#ifndef CVR_CONFIG_H
#define CVR_CONFIG_H

#include <glib.h>

#define CVR_CFG_SECTION "coverviewerxp"

typedef struct
{
	gchar *cover_directory;
	gchar *cover_keywords;
	gchar *empty_picture;
	gchar *title_format;
	gchar *font;
	gint window_width;
	gint window_height;
	gint window_x;
	gint window_y;
	gboolean has_recovery;
	gint recovery_x;
	gint recovery_y;
	gchar *monitor;
	gboolean relative;
	gint rel_x;
	gint rel_y;
	gboolean hint_valid;
	gint hint_x;
	gint hint_y;
	gchar *recovery_monitor;
	gboolean recovery_relative;
	gint recovery_rel_x;
	gint recovery_rel_y;
	gboolean recovery_hint_valid;
	gint recovery_hint_x;
	gint recovery_hint_y;
	gint slideshow_interval_ms;
	gboolean preserve_ratio;
	gboolean slideshow;
	gboolean fullscreen;
	gboolean auto_hide;
	gboolean show_buttons;
	gboolean show_index;
	gboolean show_title;
	gboolean lyrics_enabled;
	gboolean geometry_valid;
	gboolean geometry_explicit;
	gboolean dims_present;
	gint saved_window_width;
	gint saved_window_height;
} CvrConfig;

void cvr_config_init_defaults(CvrConfig *cfg);
void cvr_config_load(CvrConfig *cfg);
void cvr_config_save(const CvrConfig *cfg);
void cvr_config_clear(CvrConfig *cfg);

#endif
