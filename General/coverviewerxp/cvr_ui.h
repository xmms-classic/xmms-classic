#ifndef CVR_UI_H
#define CVR_UI_H

#include <gtk/gtk.h>

#include "xmms/skin.h"

#include "cvr_config.h"
#include "cvr_covers.h"
#include "cvr_lrc.h"
#include "cvr_metadata.h"

typedef struct
{
	gint saved_width;
	gint saved_height;
	gboolean maximized;
} CvrFrameSize;

typedef struct
{
	CvrConfig cfg;
	guint metadata_listener_id;
	guint position_listener_id;
	guint list_listener_id;
	guint state_listener_id;
	guint64 playback_id;
	GtkWidget *window;
	GtkWidget *area;
	guint tick_tag;
	gchar *current_file;
	gchar *current_title;
	guint64 load_generation;
	guint64 loaded_generation;
	gpointer loader;
	void (*covers_changed)(gpointer data);
	gpointer covers_changed_data;
	CvrTrackInfo *info;
	CvrCoverList *covers;
	guint cover_index;
	GdkPixbuf *cover_pixbuf;
	GdkPixbuf *scaled_cover;
	gint scaled_w;
	gint scaled_h;
	gboolean scaled_ratio;
	GHashTable *thumb_cache;
	GQueue *thumb_cache_lru;
	GHashTable *thumb_source_cache;
	GQueue *thumb_source_cache_lru;
	GdkPixbuf *lyrics_icon_yes;
	GdkPixbuf *lyrics_icon_no;
	gint lyrics_icon_px;
	cairo_surface_t *frame_tiles[8];
	Skin *frame_tiles_skin;
	gint frame_tiles_skin_id;
	gint frame_tiles_skin_scale;
	cairo_surface_t *chrome_cache;
	gint chrome_cache_w;
	gint chrome_cache_h;
	Skin *chrome_cache_skin;
	gint chrome_cache_skin_id;
	gint chrome_cache_skin_scale;
	gint chrome_cache_title_h;
	gint chrome_cache_index_h;
	gboolean chrome_cache_controls;
	gboolean chrome_cache_show_title;
	gboolean chrome_cache_show_index;
	gboolean chrome_cache_show_buttons;
	gboolean chrome_cache_shuffle;
	gboolean chrome_cache_repeat;
	gboolean lyrics_visible;
	gchar *lyrics_path;
	CvrLrc *lrc;
	gint lyrics_scroll;
	gint active_line;
	gint title_scroll;
	gboolean shuffle;
	gboolean repeat;
	gint slide_elapsed_ms;
	CvrFrameSize frame_size;
	gboolean resizing;
	gint resize_start_w;
	gint resize_start_h;
	gdouble resize_start_x;
	gdouble resize_start_y;
	guint settle_source_id;
	GdkPixbuf *prereduced_cover;
	GdkPixbuf *prereduced_origin;
	gint last_alloc_w;
	gint last_alloc_h;
	gboolean redraw_full_pending;
	gboolean redraw_area_pending;
	GdkRectangle redraw_area;
	cairo_surface_t *paint_backing;
	gint paint_backing_w;
	gint paint_backing_h;
	gboolean paint_backing_valid;
	gboolean closing;
	gint last_skin_id;
	gint last_skin_scale;
	GtkWidget *settings_window;
	GtkWidget *manager_window;
	GtkWidget *about_window;
	GtkWidget *editor_window;
} CvrState;

CvrState *cvr_state_new(void);
void cvr_state_free(CvrState *st);
void cvr_window_create(CvrState *st);
void cvr_request_disable(void);
void cvr_window_destroy(CvrState *st);
void cvr_window_update_track(CvrState *st, const gchar *file,
			     const gchar *title);
void cvr_window_reload_cover(CvrState *st);
void cvr_window_set_cover_visibility(CvrState *st, guint count,
				     gboolean has_embedded);
void cvr_window_apply_cover_pixbuf(CvrState *st, GdkPixbuf *pixbuf,
				   guint count, gboolean has_embedded);
void cvr_window_refresh_covers(CvrState *st);
void cvr_window_reload_lyrics(CvrState *st);
void cvr_window_apply_config(CvrState *st);
void cvr_window_redraw(CvrState *st);
void cvr_window_redraw_area(CvrState *st, gint x, gint y, gint w, gint h);
gboolean cvr_window_tick(gpointer data);
void cvr_window_toggle_fullscreen(CvrState *st);
void cvr_window_set_cover(CvrState *st, guint index);
void cvr_window_next_cover(CvrState *st, gint delta);
void cvr_window_toggle_lyrics(CvrState *st);
void cvr_window_scroll_lyrics(CvrState *st, gint delta);
void cvr_window_save_config(CvrState *st);
void cvr_window_commit_move(CvrState *st);
void cvr_window_sync_main(CvrState *st, gint x, gint y);
gint cvr_window_skin_scale(CvrState *st);
gdouble cvr_window_lscale(CvrState *st);
void cvr_window_apply_skin_size(CvrState *st, gint skin_w, gint skin_h);
void cvr_window_apply_min_size(CvrState *st);
void cvr_window_apply_default_size(CvrState *st);
void cvr_window_capture_default_size(CvrState *st);
GtkWidget *cvr_plugin_get_window(void);
gboolean cvr_plugin_get_window_geometry(gint *x, gint *y,
				       gint *skin_w, gint *skin_h);
void cvr_plugin_apply_window_size(gint skin_w, gint skin_h);
void cvr_plugin_apply_window_geometry(gint x, gint y, gint skin_w, gint skin_h);
gboolean cvr_plugin_get_drag_bar(gint *left, gint *top, gint *width,
				 gint *height, gint *scale);
gchar *cvr_window_title_text(const CvrState *st);

void cvr_menu_popup(CvrState *st, gdouble x, gdouble y);
void cvr_menu_build_model(GMenu *menu, GSimpleActionGroup *group,
			  CvrState *st);
void cvr_dialogs_about(CvrState *st);
void cvr_dialogs_settings(CvrState *st);
void cvr_manager_show(CvrState *st);
void cvr_editor_show(CvrState *st);

#endif
