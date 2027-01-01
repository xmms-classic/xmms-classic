#include "id3-fileinfo.h"
#include "config.h"
#include "id3-preference.h"
#include "../id3-edit.h"
#include "../ffmpeg/probe.h"
#include "policy.h"

#include <string.h>
#include <gio/gio.h>
#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include "libxmms/util.h"
#include "libxmms/work.h"
#include "xmms/i18n.h"


static GtkWidget *window;
static GtkWidget *save_button, *remove_button;
static gboolean edit_ready;
static GtkWidget *filename_label;
static GtkWidget *title_entry, *artist_entry, *album_entry, *year_entry;
static GtkWidget *track_entry, *genre_entry, *comment_entry;
static GtkWidget *album_artist_label, *disc_label, *composer_label;
static GtkWidget *duration_label, *bitrate_label, *rate_label;
static GtkWidget *channel_label;
static XmmsWork *probe_work;
static gchar *current_filename;
static gchar *loaded_genre;

typedef struct { FfInput *input; } Id3FileInfoResult;
typedef struct { gchar *filename; } Id3FileInfoJob;
typedef struct { XmmsWork *work; gchar *filename; } Id3FileInfoRequest;

gboolean id3_file_info_claim(const char *filename)
{
	if (!filename || g_uri_peek_scheme(filename))
		return FALSE;
	FfInput *input = NULL;

	if (ff_input_open(filename, &ffaudio_policy, NULL, &input) < 0)
		return FALSE;
	gboolean claimed = input->format && input->format->iformat &&
		g_strcmp0(input->format->iformat->name, "mp3") == 0;

	ff_input_close(input);
	return claimed;
}

static void show_error(const char *message)
{
	GtkWidget *dialog = xmms_show_message(_("File Info"), (gchar *)message,
					      _("OK"), FALSE, NULL, NULL);

	if (window)
		gtk_window_set_transient_for(GTK_WINDOW(dialog),
					     GTK_WINDOW(window));
}

static void save_cb(GtkWidget *widget, gpointer data)
{
	(void)widget;
	(void)data;
	if (!edit_ready || !current_filename ||
	    g_uri_peek_scheme(current_filename))
		return;
	const char *genre_text =
		gtk_editable_get_text(GTK_EDITABLE(genre_entry));
	int genre = g_strcmp0(genre_text, loaded_genre) == 0 ?
		ID3_EDIT_GENRE_UNCHANGED :
		ffaudio_id3_parse_genre(genre_text);

	if (genre == -3)
	{
		show_error(_("Unknown genre; use a name from the ID3 genre list or its number."));
		return;
	}
	Id3EditFields fields = {
		.title = gtk_editable_get_text(GTK_EDITABLE(title_entry)),
		.artist = gtk_editable_get_text(GTK_EDITABLE(artist_entry)),
		.album = gtk_editable_get_text(GTK_EDITABLE(album_entry)),
		.comment = gtk_editable_get_text(GTK_EDITABLE(comment_entry)),
		.year = gtk_editable_get_text(GTK_EDITABLE(year_entry)),
		.track = gtk_editable_get_text(GTK_EDITABLE(track_entry)),
		.genre = genre,
	};
	FfAudioConfig config;

	ff_audio_config_load(&config);
	char *error = id3_edit_save(current_filename, &fields,
				    !config.disable_id3v2);
	ff_audio_config_clear(&config);

	if (error)
	{
		show_error(error);
		g_free(error);
	}
	else
		gtk_window_destroy(GTK_WINDOW(window));
}

static void remove_cb(GtkWidget *widget, gpointer data)
{
	(void)widget;
	(void)data;
	if (!edit_ready || !current_filename ||
	    g_uri_peek_scheme(current_filename))
		return;
	char *error = id3_edit_v1_remove(current_filename);

	if (error)
	{
		show_error(error);
		g_free(error);
	}
	else
		gtk_window_destroy(GTK_WINDOW(window));
}

static void cancel_probe(void)
{
	if (probe_work)
	{
		XmmsWork *work = probe_work;

		probe_work = NULL;
		xmms_work_free(work);
	}
}

static void window_destroyed(GtkWidget *widget, gpointer data)
{
	(void)widget;
	(void)data;
	cancel_probe();
	window = NULL;
	save_button = remove_button = NULL;
	edit_ready = FALSE;
	filename_label = NULL;
	title_entry = artist_entry = album_entry = year_entry = NULL;
	track_entry = genre_entry = comment_entry = NULL;
	album_artist_label = disc_label = composer_label = NULL;
	duration_label = bitrate_label = rate_label = channel_label = NULL;
	g_clear_pointer(&loaded_genre, g_free);
	g_clear_pointer(&current_filename, g_free);
}

static gboolean escape_close(GtkEventControllerKey *controller, guint keyval,
			     guint keycode, GdkModifierType state, gpointer data)
{
	(void)controller;
	(void)keycode;
	(void)state;
	if (keyval != GDK_KEY_Escape)
		return FALSE;
	gtk_window_destroy(GTK_WINDOW(data));
	return TRUE;
}

static GtkWidget *attach_label(GtkWidget *grid, int row, const char *caption,
			       const char *name)
{
	GtkWidget *label = gtk_label_new(caption);
	GtkWidget *value = gtk_label_new("");

	gtk_label_set_xalign(GTK_LABEL(label), 1);
	gtk_grid_attach(GTK_GRID(grid), label, 0, row, 1, 1);
	gtk_label_set_xalign(GTK_LABEL(value), 0);
	gtk_widget_set_hexpand(value, TRUE);
	gtk_widget_set_name(value, name);
	gtk_grid_attach(GTK_GRID(grid), value, 1, row, 1, 1);
	return value;
}

static GtkWidget *attach_entry(GtkWidget *grid, int row, const char *caption,
			       const char *name)
{
	GtkWidget *label = gtk_label_new(caption);
	GtkWidget *entry = gtk_entry_new();

	gtk_label_set_xalign(GTK_LABEL(label), 1);
	gtk_grid_attach(GTK_GRID(grid), label, 0, row, 1, 1);
	gtk_widget_set_hexpand(entry, TRUE);
	gtk_widget_set_name(entry, name);
	gtk_grid_attach(GTK_GRID(grid), entry, 1, row, 1, 1);
	return entry;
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

static void set_ready(gboolean ready)
{
	edit_ready = ready;
	if (save_button)
		gtk_widget_set_sensitive(save_button, ready);
	if (remove_button)
		gtk_widget_set_sensitive(remove_button, ready);
}

static void build_window(void)
{
	GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	GtkWidget *filename_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	GtkWidget *frame, *grid, *label, *button_box, *button;
	GtkEventController *keys;

	window = gtk_window_new();
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	gtk_widget_set_name(window, "file-info");
	g_signal_connect(window, "destroy", G_CALLBACK(window_destroyed), NULL);
	xmms_work_track_window(window);
	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed", G_CALLBACK(escape_close), window);
	gtk_widget_add_controller(window, keys);
	gtk_window_set_child(GTK_WINDOW(window), vbox);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	xmms_box_pack_start(GTK_BOX(vbox), filename_hbox, FALSE, 0);
	label = gtk_label_new(_("Filename:"));
	xmms_box_pack_start(GTK_BOX(filename_hbox), label, FALSE, 0);
	filename_label = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(filename_label), 0);
	gtk_widget_set_hexpand(filename_label, TRUE);
	gtk_widget_set_name(filename_label, "file-info-filename");
	xmms_box_pack_start(GTK_BOX(filename_hbox), filename_label, TRUE, 0);
	xmms_box_pack_start(GTK_BOX(vbox), hbox, FALSE, 0);
	xmms_box_pack_start(GTK_BOX(hbox), left, FALSE, 0);
	xmms_box_pack_start(GTK_BOX(hbox), right, FALSE, 0);
	frame = gtk_frame_new(_("MP3 Tags:"));
	xmms_box_pack_start(GTK_BOX(left), frame, FALSE, 0);
	grid = new_grid(frame);
	artist_entry = attach_entry(grid, 0, _("Artist:"),
				    "file-info-artist");
	title_entry = attach_entry(grid, 1, _("Title:"), "file-info-title");
	album_entry = attach_entry(grid, 2, _("Album:"), "file-info-album");
	track_entry = attach_entry(grid, 3, _("Track:"), "file-info-track");
	year_entry = attach_entry(grid, 4, _("Year:"), "file-info-year");
	genre_entry = attach_entry(grid, 5, _("Genre:"), "file-info-genre");
	comment_entry = attach_entry(grid, 6, _("Comment:"),
				     "file-info-comment");
	album_artist_label = attach_label(grid, 7, _("Album Artist:"),
					  "file-info-album-artist");
	disc_label = attach_label(grid, 8, _("Disc:"), "file-info-disc");
	composer_label = attach_label(grid, 9, _("Composer:"),
				      "file-info-composer");
	frame = gtk_frame_new(_("Technical Info:"));
	xmms_box_pack_start(GTK_BOX(right), frame, FALSE, 0);
	grid = new_grid(frame);
	duration_label = attach_label(grid, 0, _("Duration:"),
				      "file-info-duration");
	bitrate_label = attach_label(grid, 1, _("Bitrate:"),
				     "file-info-bitrate");
	rate_label = attach_label(grid, 2, _("Sample Rate:"),
				  "file-info-rate");
	channel_label = attach_label(grid, 3, _("Channels:"),
				     "file-info-channels");
	button_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_halign(button_box, GTK_ALIGN_END);
	xmms_box_pack_start(GTK_BOX(vbox), button_box, FALSE, 0);
	save_button = gtk_button_new_with_label(_("Save"));
	gtk_widget_set_name(save_button, "file-info-save");
	g_signal_connect(save_button, "clicked", G_CALLBACK(save_cb), NULL);
	xmms_box_pack_start(GTK_BOX(button_box), save_button, TRUE, 0);
	remove_button = gtk_button_new_with_label(_("Remove ID3v1"));
	gtk_widget_set_name(remove_button, "file-info-remove-id3v1");
	g_signal_connect(remove_button, "clicked", G_CALLBACK(remove_cb), NULL);
	xmms_box_pack_start(GTK_BOX(button_box), remove_button, TRUE, 0);
	button = gtk_button_new_with_label(_("Close"));
	gtk_widget_set_name(button, "file-info-close");
	g_signal_connect_swapped(button, "clicked",
				 G_CALLBACK(gtk_window_destroy), window);
	xmms_box_pack_start(GTK_BOX(button_box), button, TRUE, 0);
	set_ready(FALSE);
}

static void set_label(GtkWidget *label, const char *text)
{
	gtk_label_set_text(GTK_LABEL(label), text && *text ? text : "");
}

static void set_number_entry(GtkWidget *entry, int value)
{
	char text[16] = "";

	if (value > 0)
		g_snprintf(text, sizeof text, "%d", value);
	gtk_editable_set_text(GTK_EDITABLE(entry), text);
}

static void set_number_label(GtkWidget *label, int value)
{
	char text[16] = "";

	if (value > 0)
		g_snprintf(text, sizeof text, "%d", value);
	set_label(label, text);
}

static void set_entry_text(GtkWidget *entry, const char *text)
{
	gtk_editable_set_text(GTK_EDITABLE(entry), text ? text : "");
}

static void apply_info(const char *filename, const FfInput *input)
{
	if (!window)
		build_window();
	const InputTags *tags = input ? &input->tags : NULL;
	char text[64];

	set_label(filename_label, filename);
	set_entry_text(artist_entry, tags ? tags->artist : NULL);
	set_entry_text(title_entry, tags ? tags->title : NULL);
	set_entry_text(album_entry, tags ? tags->album : NULL);
	set_entry_text(comment_entry, tags ? tags->comment : NULL);
	set_entry_text(genre_entry, tags ? tags->genre : NULL);
	g_clear_pointer(&loaded_genre, g_free);
	loaded_genre = g_strdup(tags && tags->genre ? tags->genre : "");
	if (tags && tags->date && *tags->date)
		set_entry_text(year_entry, tags->date);
	else
		set_number_entry(year_entry, tags ? tags->year : 0);
	set_number_entry(track_entry, tags ? tags->track : 0);
	set_number_label(disc_label, tags ? tags->disc : 0);
	set_label(album_artist_label, tags ? tags->album_artist : NULL);
	set_label(composer_label, tags ? tags->composer : NULL);
	if (input && input->duration_ms > 0 && input->duration_ms <= G_MAXINT)
		g_snprintf(text, sizeof text, "%lld:%02d",
			   (long long)(input->duration_ms / 60000),
			   (int)(input->duration_ms / 1000) % 60);
	else
		g_strlcpy(text, "N/A", sizeof text);
	set_label(duration_label, text);
	if (input && input->bitrate_bps > 0 && input->bitrate_bps <= G_MAXINT)
		g_snprintf(text, sizeof text, "%d kbps",
			   (int)(input->bitrate_bps / 1000));
	else
		g_strlcpy(text, "N/A", sizeof text);
	set_label(bitrate_label, text);
	if (input && input->sample_rate > 0)
		g_snprintf(text, sizeof text, "%d Hz", input->sample_rate);
	else
		g_strlcpy(text, "N/A", sizeof text);
	set_label(rate_label, text);
	if (input && input->channels == 1)
		g_strlcpy(text, "Mono", sizeof text);
	else if (input && input->channels == 2)
		g_strlcpy(text, "Stereo", sizeof text);
	else if (input && input->channels > 2)
		g_snprintf(text, sizeof text, "%d channels", input->channels);
	else
		g_strlcpy(text, "N/A", sizeof text);
	set_label(channel_label, text);
	g_autofree gchar *base = filename ? g_path_get_basename(filename) :
		g_strdup("");
	g_autofree gchar *title = g_strdup_printf(_("File Info - %s"), base);
	gtk_window_set_title(GTK_WINDOW(window), title);
	gtk_window_present(GTK_WINDOW(window));
}

static void set_busy(gboolean busy)
{
	if (window)
		g_object_set_data(G_OBJECT(window), "file-info-busy",
				  busy ? GINT_TO_POINTER(1) : NULL);
}

static gpointer probe_run(gpointer data, GCancellable *cancel)
{
	Id3FileInfoJob *job = data;

	if (g_cancellable_is_cancelled(cancel))
		return NULL;
	Id3FileInfoResult *result = g_new0(Id3FileInfoResult, 1);

	if (ff_input_open(job->filename, &ffaudio_policy, NULL,
			  &result->input) < 0)
	{
		g_free(result);
		return NULL;
	}
	FfAudioConfig config;

	ff_audio_config_load(&config);
	ffaudio_apply_id3_preference(job->filename, result->input, &config);
	ff_audio_config_clear(&config);
	return result;
}

static void job_free(gpointer data)
{
	Id3FileInfoJob *job = data;

	if (!job)
		return;
	g_free(job->filename);
	g_free(job);
}

static void result_free(gpointer data)
{
	Id3FileInfoResult *result = data;

	if (!result)
		return;
	if (result->input)
		ff_input_close(result->input);
	g_free(result);
}

static void request_free(gpointer data)
{
	Id3FileInfoRequest *request = data;

	if (!request)
		return;
	g_free(request->filename);
	g_free(request);
}

static void probe_done(gpointer result, gpointer data)
{
	Id3FileInfoRequest *request = data;
	XmmsWork *work = request->work;

	if (window)
	{
		Id3FileInfoResult *info = result;

		apply_info(request->filename, info ? info->input : NULL);
		set_ready(info && info->input);
		set_busy(FALSE);
	}
	if (probe_work == work)
	{
		probe_work = NULL;
		xmms_work_free(work);
	}
}

void id3_file_info_box(char *filename)
{
	cancel_probe();
	if (window)
		gtk_window_destroy(GTK_WINDOW(window));
	g_free(current_filename);
	current_filename = g_strdup(filename);
	build_window();
	apply_info(filename, NULL);
	set_ready(FALSE);
	set_busy(TRUE);
	XmmsWork *work = xmms_work_new(NULL);
	Id3FileInfoRequest *request = g_new0(Id3FileInfoRequest, 1);
	Id3FileInfoJob *job = g_new0(Id3FileInfoJob, 1);

	request->work = work;
	request->filename = g_strdup(filename);
	job->filename = g_strdup(filename);
	if (!xmms_work_submit(work, "dialog.mp3-file-probe", probe_run, job,
			      job_free, result_free, probe_done, request,
			      request_free, NULL))
	{
		job_free(job);
		request_free(request);
		set_busy(FALSE);
		xmms_work_free(work);
		return;
	}
	probe_work = work;
}
