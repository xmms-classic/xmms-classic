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
	gint slideshow_interval_ms;
	gboolean preserve_ratio;
	gboolean slideshow;
	gboolean skinned;
	gboolean fullscreen;
	gboolean auto_hide;
	gboolean show_buttons;
	gboolean show_index;
	gboolean show_title;
	gboolean lyrics_enabled;
} CvrConfig;

void cvr_config_init_defaults(CvrConfig *cfg);
void cvr_config_load(CvrConfig *cfg);
void cvr_config_save(const CvrConfig *cfg);
void cvr_config_clear(CvrConfig *cfg);

#endif
