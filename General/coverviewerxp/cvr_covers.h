#ifndef CVR_COVERS_H
#define CVR_COVERS_H

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>
#include <glib.h>

#include "cvr_config.h"
#include "cvr_metadata.h"

typedef struct
{
	GPtrArray *paths;
	gchar *album_dir;
} CvrCoverList;

gboolean cvr_image_supported(const gchar *path);
CvrCoverList *cvr_covers_find(const CvrTrackInfo *info,
			      const gchar *track_filename,
			      const gchar *cover_dir,
			      const gchar *keywords);
void cvr_cover_list_free(CvrCoverList *list);
GdkPixbuf *cvr_pixbuf_from_file(const gchar *path);
GdkPixbuf *cvr_pixbuf_from_bytes(GBytes *bytes);
GdkPixbuf *cvr_pixbuf_from_file_bounded(const gchar *path, gint max_edge,
					GCancellable *cancel);
GdkPixbuf *cvr_pixbuf_from_bytes_bounded(GBytes *bytes, gint max_edge,
					 GCancellable *cancel);
gchar *cvr_cover_add_from_file(const CvrConfig *cfg, const CvrTrackInfo *info,
			       const gchar *source_path, GError **error);
gboolean cvr_cover_remove(const gchar *path, GError **error);
gboolean cvr_save_folder_icon(const gchar *image_path, const gchar *album_dir,
			      GError **error);

#endif
