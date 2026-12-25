/* Shared read-only File Info dialog for the codec Input plugins: it copies
 * the given values into labels, shows N/A where duration, bitrate, sample
 * rate or channel count are unknown, and has no control that writes. */
#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>

#include "libxmms/util.h"
#include <xmms/i18n.h>

#include "file-info.h"

static GtkWidget *window;
static GtkWidget *filename_value, *artist_value, *title_value;
static GtkWidget *album_artist_value, *album_value, *disc_value;
static GtkWidget *track_value, *year_value, *genre_value;
static GtkWidget *composer_value, *comment_value;
static GtkWidget *duration_value, *bitrate_value, *rate_value;
static GtkWidget *channel_value;

static void set_value(GtkWidget *label, const char *text)
{
	gtk_label_set_text(GTK_LABEL(label), text && *text ? text : "");
}

static void attach_row(GtkWidget *grid, int row, const char *caption,
		       GtkWidget **value, const char *name)
{
	GtkWidget *label = gtk_label_new(caption);

	gtk_label_set_xalign(GTK_LABEL(label), 1);
	gtk_label_set_yalign(GTK_LABEL(label), 0.5);
	gtk_grid_attach(GTK_GRID(grid), label, 0, row, 1, 1);

	*value = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(*value), 0);
	gtk_widget_set_hexpand(*value, TRUE);
	gtk_widget_set_name(*value, name);
	gtk_grid_attach(GTK_GRID(grid), *value, 1, row, 1, 1);
}

static GtkWidget *new_grid(GtkWidget *frame)
{
	GtkWidget *grid = gtk_grid_new();

	gtk_widget_set_margin_start(grid, 5);
	gtk_widget_set_margin_end(grid, 5);
	gtk_widget_set_margin_top(grid, 5);
	gtk_widget_set_margin_bottom(grid, 5);
	gtk_grid_set_row_spacing(GTK_GRID(grid), 5);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
	gtk_frame_set_child(GTK_FRAME(frame), grid);
	return grid;
}

static void window_destroyed(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	window = NULL;
}

static gboolean escape_close(GtkEventControllerKey *controller, guint keyval,
			     guint keycode, GdkModifierType state, gpointer data)
{
	(void) controller;
	(void) keycode;
	(void) state;
	if (keyval != GDK_KEY_Escape)
		return FALSE;
	gtk_window_destroy(GTK_WINDOW(data));
	return TRUE;
}

static void build_window(void)
{
	GtkWidget *vbox, *hbox, *left_vbox, *right_vbox;
	GtkWidget *filename_hbox, *frame, *grid, *button_box, *button, *label;
	GtkEventController *keys;

	window = gtk_window_new();
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	gtk_widget_set_name(window, "file-info");
	g_signal_connect(window, "destroy", G_CALLBACK(window_destroyed), NULL);
	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed", G_CALLBACK(escape_close), window);
	gtk_widget_add_controller(window, keys);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(window), vbox);

	filename_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	xmms_box_pack_start(GTK_BOX(vbox), filename_hbox, FALSE, 0);
	label = gtk_label_new(_("Filename:"));
	xmms_box_pack_start(GTK_BOX(filename_hbox), label, FALSE, 0);
	filename_value = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(filename_value), 0);
	gtk_widget_set_hexpand(filename_value, TRUE);
	gtk_widget_set_name(filename_value, "file-info-filename");
	xmms_box_pack_start(GTK_BOX(filename_hbox), filename_value, TRUE, 0);

	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	xmms_box_pack_start(GTK_BOX(vbox), hbox, FALSE, 0);

	left_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	xmms_box_pack_start(GTK_BOX(hbox), left_vbox, FALSE, 0);
	frame = gtk_frame_new(_("Tags:"));
	xmms_box_pack_start(GTK_BOX(left_vbox), frame, FALSE, 0);
	grid = new_grid(frame);
	attach_row(grid, 0, _("Artist:"), &artist_value, "file-info-artist");
	attach_row(grid, 1, _("Album Artist:"), &album_artist_value,
		   "file-info-album-artist");
	attach_row(grid, 2, _("Title:"), &title_value, "file-info-title");
	attach_row(grid, 3, _("Album:"), &album_value, "file-info-album");
	attach_row(grid, 4, _("Disc:"), &disc_value, "file-info-disc");
	attach_row(grid, 5, _("Track:"), &track_value, "file-info-track");
	attach_row(grid, 6, _("Year:"), &year_value, "file-info-year");
	attach_row(grid, 7, _("Genre:"), &genre_value, "file-info-genre");
	attach_row(grid, 8, _("Composer:"), &composer_value,
		   "file-info-composer");
	attach_row(grid, 9, _("Comment:"), &comment_value,
		   "file-info-comment");

	right_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	xmms_box_pack_start(GTK_BOX(hbox), right_vbox, FALSE, 0);
	frame = gtk_frame_new(_("Technical Info:"));
	xmms_box_pack_start(GTK_BOX(right_vbox), frame, FALSE, 0);
	grid = new_grid(frame);
	attach_row(grid, 0, _("Duration:"), &duration_value,
		   "file-info-duration");
	attach_row(grid, 1, _("Bitrate:"), &bitrate_value, "file-info-bitrate");
	attach_row(grid, 2, _("Sample Rate:"), &rate_value, "file-info-rate");
	attach_row(grid, 3, _("Channels:"), &channel_value,
		   "file-info-channels");

	button_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(button_box), TRUE);
	gtk_widget_set_halign(button_box, GTK_ALIGN_END);
	xmms_box_pack_start(GTK_BOX(vbox), button_box, FALSE, 0);
	button = gtk_button_new_with_label(_("Close"));
	gtk_widget_set_name(button, "file-info-close");
	g_signal_connect_swapped(button, "clicked",
				 G_CALLBACK(gtk_window_destroy), window);
	xmms_box_pack_start(GTK_BOX(button_box), button, TRUE, 0);
}

void codec_file_info_box(const char *filename, const CodecFileInfo *info)
{
	const InputTags *tags = info ? info->tags : NULL;
	g_autofree gchar *text = NULL;

	if (!window)
		build_window();

	set_value(filename_value, filename);
	set_value(artist_value, tags ? tags->artist : NULL);
	set_value(album_artist_value, tags ? tags->album_artist : NULL);
	set_value(title_value, tags ? tags->title : NULL);
	set_value(album_value, tags ? tags->album : NULL);
	set_value(genre_value, tags ? tags->genre : NULL);
	set_value(composer_value, tags ? tags->composer : NULL);
	set_value(comment_value, tags ? tags->comment : NULL);

	if (tags && tags->disc > 0)
		text = g_strdup_printf("%d", tags->disc);
	set_value(disc_value, text);
	g_clear_pointer(&text, g_free);

	if (tags && tags->track > 0)
		text = g_strdup_printf("%d", tags->track);
	set_value(track_value, text);
	g_clear_pointer(&text, g_free);

	if (tags && tags->date && *tags->date)
		text = g_strdup(tags->date);
	else if (tags && tags->year > 0)
		text = g_strdup_printf("%d", tags->year);
	set_value(year_value, text);
	g_clear_pointer(&text, g_free);

	if (info && info->duration_ms >= 0 && info->duration_ms <= G_MAXINT)
		text = g_strdup_printf("%lld:%02d",
				       (long long)(info->duration_ms / 60000),
				       (int)(info->duration_ms / 1000) % 60);
	else
		text = g_strdup("N/A");
	set_value(duration_value, text);
	g_clear_pointer(&text, g_free);

	if (info && info->bitrate_bps >= 0 && info->bitrate_bps <= G_MAXINT)
		text = g_strdup_printf("%d kbps",
				       (int)(info->bitrate_bps / 1000));
	else
		text = g_strdup("N/A");
	set_value(bitrate_value, text);
	g_clear_pointer(&text, g_free);

	if (info && info->sample_rate > 0)
		text = g_strdup_printf("%d Hz", info->sample_rate);
	else
		text = g_strdup("N/A");
	set_value(rate_value, text);
	g_clear_pointer(&text, g_free);

	if (info && info->channels == 1)
		text = g_strdup("Mono");
	else if (info && info->channels == 2)
		text = g_strdup("Stereo");
	else if (info && info->channels > 2)
		text = g_strdup_printf("%d channels", info->channels);
	else
		text = g_strdup("N/A");
	set_value(channel_value, text);
	g_clear_pointer(&text, g_free);

	g_autofree gchar *base = filename ? g_path_get_basename(filename)
					  : g_strdup("");

	text = g_strdup_printf(_("File Info - %s"), base);
	gtk_window_set_title(GTK_WINDOW(window), text);
	gtk_window_present(GTK_WINDOW(window));
}
