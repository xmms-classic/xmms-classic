#ifndef CVR_PATHS_H
#define CVR_PATHS_H

#include <glib.h>

#define CVR_NAME "CoverViewerXP"

gchar *cvr_cover_directory_default(void);
gchar *cvr_lyrics_directory(void);
gchar *cvr_asset_path(const gchar *name);
gboolean cvr_ensure_dir(const gchar *path);
gchar *cvr_sanitize_component(const gchar *text);
gchar *cvr_lyrics_file_path(const gchar *artist, const gchar *title);

#endif
