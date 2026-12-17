/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <libxmms/xentry.h>
#include <libxmms/util.h>
#include <gdk/gdkkeysyms.h>
#include "mpg123.h"
#include "id3v2-write.h"
#include <X11/Xlib.h>
#include "xmms/widget.h"
#include "xmms/util_dialog.h"

static GtkWidget *window = NULL;
static GtkWidget *filename_entry, *id3_frame;
static GtkWidget *title_entry, *artist_entry, *album_entry, *year_entry;
static GtkWidget *tracknum_entry, *comment_entry, *genre_combo;
static GtkWidget *mpeg_level, *mpeg_bitrate, *mpeg_samplerate, *mpeg_flags;
static GtkWidget *mpeg_fileinfo;

static GList *genre_list;
struct genre_item {
	const char *name;
	int id;
};
static int current_genre;
static char *current_filename;

extern char *mpg123_filename;
extern int mpg123_bitrate, mpg123_frequency, mpg123_layer, mpg123_lsf, mpg123_mode;
extern gboolean mpg123_stereo, mpg123_mpeg25;

#define MAX_STR_LEN 100

static void label_set_text(GtkWidget * label, char *str, ...)
G_GNUC_PRINTF(2, 3);

static void set_entry_tag(GtkEntry * entry, char * tag, int length)
{
	char *text = g_strchomp(g_strndup(tag, length));
	gtk_editable_set_text(GTK_EDITABLE(entry), text);
	g_free(text);
}

static G_GNUC_UNUSED void get_entry_tag(GtkEntry * entry, char * tag, int length)
{
	strncpy(tag, gtk_editable_get_text(GTK_EDITABLE(entry)), length);
}

static gboolean mpg123_file_info_text_fits_id3v1(const char *text, size_t length)
{
	return strlen(text) <= length;
}

static struct id3v2tag_t *mpg123_file_info_get_id3v2(FILE *file)
{
	struct id3_tag *id3;
	struct id3v2tag_t *tag;
	if (!file)
		return NULL;
	fseek(file, 0, SEEK_SET);
	id3 = id3_open_fp(file, 0);
	if (!id3)
		return NULL;
	tag = mpg123_id3v2_get(id3);
	id3_close(id3);
	return tag;
}

static G_GNUC_UNUSED char *mpg123_file_info_get_id3v2_title(FILE *file)
{
	struct id3v2tag_t *tag = mpg123_file_info_get_id3v2(file);
	char *title = tag && tag->title ? g_strdup(tag->title) : NULL;
	if (tag)
		mpg123_id3v2_destroy(tag);
	return title;
}

static int genre_find_index(GList *genres, int id)
{
	GList *list = genres;
	int idx = 0;
	while (genres)
	{
		struct genre_item *item = genres->data;
		if (item->id == id)
			break;
		idx++;
		genres = genres->next;
	}
	return genres || id == 0xff ? idx : genre_find_index(list, 0xff);
}

static int genre_find_name_index(GList *genres, const char *name)
{
	GList *list = genres;
	int idx = 0;
	for (; genres && name; genres = genres->next, idx++)
	{
		struct genre_item *item = genres->data;
		if (!strcasecmp(item->name, name) ||
		    (item->id < GENRE_MAX &&
		     !strcasecmp(mpg123_id3_genres[item->id], name)))
			break;
	}
	return genres ? idx : genre_find_index(list, 0xff);
}

static int genre_comp_func(gconstpointer a, gconstpointer b)
{
	const struct genre_item *ga = a, *gb = b;
	return strcasecmp(ga->name, gb->name);
}

static void save_cb(GtkWidget * w, gpointer data)
{
	int tracknum;
	struct id3v1tag_t tag;
	char *msg = NULL;
	gboolean id3v2_found = FALSE;

	if (!strncasecmp(current_filename, "http://", 7))
		return;

	if (!mpg123_cfg.disable_id3v2 &&
	    !mpg123_id3v2_write_fields(
		current_filename,
		gtk_editable_get_text(GTK_EDITABLE(title_entry)),
		gtk_editable_get_text(GTK_EDITABLE(artist_entry)),
		gtk_editable_get_text(GTK_EDITABLE(album_entry)),
		gtk_editable_get_text(GTK_EDITABLE(comment_entry)),
		gtk_editable_get_text(GTK_EDITABLE(year_entry)),
		gtk_editable_get_text(GTK_EDITABLE(tracknum_entry)),
		current_genre == 0xff ? -1 : current_genre,
		&id3v2_found, &msg) &&
	    !msg)
		msg = g_strdup(_("Couldn't write tag!"));

	if (!msg && !id3v2_found)
	{
		tracknum = atoi(gtk_editable_get_text(GTK_EDITABLE(tracknum_entry)));
		if (!mpg123_file_info_text_fits_id3v1(
			gtk_editable_get_text(GTK_EDITABLE(title_entry)),
			sizeof (tag.title)) ||
		    !mpg123_file_info_text_fits_id3v1(
			gtk_editable_get_text(GTK_EDITABLE(artist_entry)),
			sizeof (tag.artist)) ||
		    !mpg123_file_info_text_fits_id3v1(
			gtk_editable_get_text(GTK_EDITABLE(album_entry)),
			sizeof (tag.album)) ||
		    !mpg123_file_info_text_fits_id3v1(
			gtk_editable_get_text(GTK_EDITABLE(year_entry)),
			sizeof (tag.year)) ||
		    !mpg123_file_info_text_fits_id3v1(
			gtk_editable_get_text(GTK_EDITABLE(comment_entry)),
			tracknum > 0 ? sizeof (tag.u.v1_1.comment) :
			sizeof (tag.u.v1_0.comment)))
			msg = g_strdup_printf(_("%s\nOne or more fields are too long for an ID3v1 tag."),
					      _("Couldn't write tag!"));
		else
		{
			char *detail = id3v1_write_tag(
				current_filename,
				gtk_editable_get_text(GTK_EDITABLE(title_entry)),
				gtk_editable_get_text(GTK_EDITABLE(artist_entry)),
				gtk_editable_get_text(GTK_EDITABLE(album_entry)),
				gtk_editable_get_text(GTK_EDITABLE(year_entry)),
				gtk_editable_get_text(GTK_EDITABLE(comment_entry)),
				tracknum, current_genre);
			if (detail)
			{
				msg = g_strdup_printf(_("%s\n%s"),
						      _("Couldn't write tag!"),
						      detail);
				g_free(detail);
			}
		}
	}
	if (msg)
	{
		GtkWidget *mwin = xmms_show_message(_("File Info"), msg,
						    _("OK"), FALSE, NULL, NULL);
		gtk_window_set_transient_for(GTK_WINDOW(mwin),
					     GTK_WINDOW(window));
		g_free(msg);
	}
	else
		gtk_window_destroy(GTK_WINDOW(window));
}

static void label_set_text(GtkWidget * label, char *str, ...)
{
	va_list args;
	char tempstr[MAX_STR_LEN];

	va_start(args, str);
	g_vsnprintf(tempstr, MAX_STR_LEN, str, args);
	va_end(args);

	gtk_label_set_text(GTK_LABEL(label), tempstr);
}

static void remove_id3_cb(GtkWidget * w, gpointer data)
{
	char *detail, *msg = NULL;

	if (!strncasecmp(current_filename, "http://", 7))
		return;
	detail = id3v1_remove_tag(current_filename);
	if (detail)
	{
		msg = g_strdup_printf(_("%s\n%s"), _("Couldn't remove tag!"),
				      detail);
		g_free(detail);
		GtkWidget *mwin = xmms_show_message(_("File Info"), msg,
						    _("OK"), FALSE, NULL, NULL);
		gtk_window_set_transient_for(GTK_WINDOW(mwin),
					     GTK_WINDOW(window));
		g_free(msg);
	}
	else
		gtk_window_destroy(GTK_WINDOW(window));
}

static void set_mpeg_level_label(gboolean mpeg25, int lsf, int layer)
{
	if (mpeg25)
		label_set_text(mpeg_level, "MPEG 2.5, layer %d", layer);
	else
		label_set_text(mpeg_level, "MPEG %d, layer %d", lsf + 1, layer);
}

static char* channel_mode_name(int mode)
{
	static const char *channel_mode[] =
		{N_("Stereo"), N_("Joint stereo"),
		 N_("Dual channel"), N_("Single channel")};
	if (mode < 0 || mode > 3)
		return "";
	return gettext(channel_mode[mode]);
}

static void file_info_http(char *filename)
{
	gtk_widget_set_sensitive(id3_frame, FALSE);
	if (mpg123_filename && !strcmp(filename, mpg123_filename) &&
	    mpg123_bitrate != 0)
	{
		set_mpeg_level_label(mpg123_mpeg25, mpg123_lsf, mpg123_layer);
		label_set_text(mpeg_bitrate, _("Bitrate: %d kb/s"),
			       mpg123_bitrate);
		label_set_text(mpeg_samplerate, _("Samplerate: %d Hz"),
			       mpg123_frequency);
		label_set_text(mpeg_flags, "%s",
			       channel_mode_name(mpg123_mode));
	}
}

static void genre_set_current_from_index(guint index)
{
	struct genre_item *item = g_list_nth_data(genre_list, index);

	current_genre = item ? item->id : 0;
}

static void genre_selected(GtkDropDown * dropdown, GParamSpec * pspec,
			   gpointer data)
{
	genre_set_current_from_index(gtk_drop_down_get_selected(dropdown));
}

static void genre_select_index(guint index)
{
	gtk_drop_down_set_selected(GTK_DROP_DOWN(genre_combo), index);
	genre_set_current_from_index(index);
}

static void file_info_set_text(GtkWidget *entry, const char *text)
{
	if (text)
		gtk_editable_set_text(GTK_EDITABLE(entry), text);
}

static void file_info_set_int(GtkWidget *entry, int value)
{
	char text[16];

	if (value <= 0)
		return;
	g_snprintf(text, sizeof (text), "%d", value);
	gtk_editable_set_text(GTK_EDITABLE(entry), text);
}

static void genre_set_popdown(GtkWidget *combo, GList *genres)
{
	GtkStringList *strings = gtk_string_list_new(NULL);

	while (genres)
	{
		struct genre_item *item = genres->data;

		gtk_string_list_append(strings, item->name);
		genres = genres->next;
	}
	gtk_drop_down_set_model(GTK_DROP_DOWN(combo), G_LIST_MODEL(strings));
	g_object_unref(strings);
}

static void file_info_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static GtkWidget *file_info_entry_new(gint max_length)
{
	GtkWidget *entry = gtk_entry_new();

	gtk_entry_set_max_length(GTK_ENTRY(entry), max_length);
	return entry;
}

static void file_info_grid_attach(GtkGrid * grid, GtkWidget * child,
				  guint column, guint row, guint colspan,
				  gint xpad, gint ypad)
{
	gtk_widget_set_margin_start(child, xpad);
	gtk_widget_set_margin_end(child, xpad);
	gtk_widget_set_margin_top(child, ypad);
	gtk_widget_set_margin_bottom(child, ypad);
	gtk_grid_attach(grid, child, column, row, colspan, 1);
}

void mpg123_file_info_box(char *filename)
{
	int i;
	struct id3v1tag_t tag;
	FILE *fh;
	char *tmp, *title;
	const char *emphasis[4];
	const char *bool_label[2];

	emphasis[0] = _("None");
	emphasis[1] = _("50/15 ms");
	emphasis[2] = "";
	emphasis[3] = _("CCITT J.17");
	bool_label[0] = _("No");
	bool_label[1] = _("Yes");

	if (!window)
	{
		GtkWidget *vbox, *hbox, *left_vbox, *table;
		GtkWidget *mpeg_frame, *mpeg_box;
		GtkWidget *label, *filename_hbox;
		GtkWidget *bbox, *save, *remove_id3, *cancel;

		window = gtk_window_new();
		gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
		g_signal_connect(window, "destroy",
				 G_CALLBACK(file_info_destroyed), &window);
		widget_connect_key(window, util_dialog_keypress_cb, NULL);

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
		filename_entry = xmms_entry_new();
		gtk_editable_set_editable(GTK_EDITABLE(filename_entry), FALSE);
		xmms_box_pack_start(GTK_BOX(filename_hbox), filename_entry,
				     TRUE, 0);

		hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		xmms_box_pack_start(GTK_BOX(vbox), hbox, FALSE, 0);

		left_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
		xmms_box_pack_start(GTK_BOX(hbox), left_vbox, FALSE, 0);

		id3_frame = gtk_frame_new(_("ID3 Tag:"));
		xmms_box_pack_start(GTK_BOX(left_vbox), id3_frame, FALSE, 0);

		table = gtk_grid_new();
		gtk_widget_set_margin_start(table, 5);
		gtk_widget_set_margin_end(table, 5);
		gtk_widget_set_margin_top(table, 5);
		gtk_widget_set_margin_bottom(table, 5);
		gtk_frame_set_child(GTK_FRAME(id3_frame), table);

		label = gtk_label_new(_("Title:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		file_info_grid_attach(GTK_GRID(table), label, 0, 0, 1, 5, 5);

		title_entry = gtk_entry_new();
		gtk_widget_set_hexpand(title_entry, TRUE);
		gtk_widget_set_vexpand(title_entry, TRUE);
		file_info_grid_attach(GTK_GRID(table), title_entry, 1, 0, 3, 0, 5);

		label = gtk_label_new(_("Artist:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		file_info_grid_attach(GTK_GRID(table), label, 0, 1, 1, 5, 5);

		artist_entry = file_info_entry_new(30);
		gtk_widget_set_hexpand(artist_entry, TRUE);
		gtk_widget_set_vexpand(artist_entry, TRUE);
		file_info_grid_attach(GTK_GRID(table), artist_entry, 1, 1, 3, 0, 5);

		label = gtk_label_new(_("Album:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		file_info_grid_attach(GTK_GRID(table), label, 0, 2, 1, 5, 5);

		album_entry = file_info_entry_new(30);
		gtk_widget_set_hexpand(album_entry, TRUE);
		gtk_widget_set_vexpand(album_entry, TRUE);
		file_info_grid_attach(GTK_GRID(table), album_entry, 1, 2, 3, 0, 5);

		label = gtk_label_new(_("Comment:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		file_info_grid_attach(GTK_GRID(table), label, 0, 3, 1, 5, 5);

		comment_entry = file_info_entry_new(30);
		gtk_widget_set_hexpand(comment_entry, TRUE);
		gtk_widget_set_vexpand(comment_entry, TRUE);
		file_info_grid_attach(GTK_GRID(table), comment_entry, 1, 3, 3, 0, 5);

		label = gtk_label_new(_("Year:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		file_info_grid_attach(GTK_GRID(table), label, 0, 4, 1, 5, 5);

		year_entry = file_info_entry_new(4);
		gtk_widget_set_size_request(year_entry, 40, -1);
		gtk_widget_set_hexpand(year_entry, TRUE);
		gtk_widget_set_vexpand(year_entry, TRUE);
		file_info_grid_attach(GTK_GRID(table), year_entry, 1, 4, 1, 0, 5);

		label = gtk_label_new(_("Track number:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		file_info_grid_attach(GTK_GRID(table), label, 2, 4, 1, 5, 5);

		tracknum_entry = file_info_entry_new(3);
		gtk_widget_set_size_request(tracknum_entry, 40, -1);
		gtk_widget_set_hexpand(tracknum_entry, TRUE);
		gtk_widget_set_vexpand(tracknum_entry, TRUE);
		file_info_grid_attach(GTK_GRID(table), tracknum_entry, 3, 4, 1, 0, 5);

		label = gtk_label_new(_("Genre:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1.0);
		file_info_grid_attach(GTK_GRID(table), label, 0, 5, 1, 5, 5);

		genre_combo = gtk_drop_down_new(NULL, NULL);
		if (!genre_list)
		{
			struct genre_item *item;

			for (i = 0; i < GENRE_MAX; i++)
			{
				item = g_malloc(sizeof (*item));
				item->name = gettext(mpg123_id3_genres[i]);
				item->id = i;
				genre_list = g_list_prepend(genre_list, item);
			}
			item = g_malloc(sizeof (*item));
			item->name = "";
			item->id = 0xff;
			genre_list = g_list_prepend(genre_list, item);
			genre_list = g_list_sort(genre_list, genre_comp_func);
		}
		genre_set_popdown(genre_combo, genre_list);
		g_signal_connect(genre_combo, "notify::selected",
				 G_CALLBACK(genre_selected), NULL);
		gtk_widget_set_hexpand(genre_combo, TRUE);
		file_info_grid_attach(GTK_GRID(table), genre_combo, 1, 5, 3, 0, 5);

		bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
		gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
		gtk_widget_set_halign(bbox, GTK_ALIGN_END);
		xmms_box_pack_start(GTK_BOX(left_vbox), bbox, FALSE, 0);

		save = gtk_button_new_with_label(_("Save"));
		g_signal_connect(save, "clicked", G_CALLBACK(save_cb), NULL);
		xmms_box_pack_start(GTK_BOX(bbox), save, TRUE, 0);

		remove_id3 = gtk_button_new_with_label(_("Remove ID3"));
		g_signal_connect(remove_id3, "clicked",
				 G_CALLBACK(remove_id3_cb), NULL);
		xmms_box_pack_start(GTK_BOX(bbox), remove_id3, TRUE, 0);

		cancel = gtk_button_new_with_label(_("Cancel"));
		g_signal_connect_swapped(cancel, "clicked",
					 G_CALLBACK(gtk_window_destroy), window);
		xmms_box_pack_start(GTK_BOX(bbox), cancel, TRUE, 0);
		gtk_window_set_default_widget(GTK_WINDOW(window), save);

		mpeg_frame = gtk_frame_new(_("MPEG Info:"));
		xmms_box_pack_start(GTK_BOX(hbox), mpeg_frame, FALSE, 0);

		mpeg_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
		gtk_widget_set_margin_start(mpeg_box, 10);
		gtk_widget_set_margin_end(mpeg_box, 10);
		gtk_widget_set_margin_top(mpeg_box, 10);
		gtk_widget_set_margin_bottom(mpeg_box, 10);
		gtk_frame_set_child(GTK_FRAME(mpeg_frame), mpeg_box);
		gtk_box_set_spacing(GTK_BOX(mpeg_box), 0);

		mpeg_level = gtk_label_new("");
		gtk_widget_set_size_request(mpeg_level, 120, -1);
		gtk_label_set_xalign(GTK_LABEL(mpeg_level), 0.0);
		gtk_label_set_yalign(GTK_LABEL(mpeg_level), 0.0);
		xmms_box_pack_start(GTK_BOX(mpeg_box), mpeg_level, FALSE, 0);

		mpeg_bitrate = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(mpeg_bitrate), 0.0);
		gtk_label_set_yalign(GTK_LABEL(mpeg_bitrate), 0.0);
		gtk_label_set_justify(GTK_LABEL(mpeg_bitrate),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(mpeg_box), mpeg_bitrate, FALSE, 0);

		mpeg_samplerate = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(mpeg_samplerate), 0.0);
		gtk_label_set_yalign(GTK_LABEL(mpeg_samplerate), 0.0);
		xmms_box_pack_start(GTK_BOX(mpeg_box), mpeg_samplerate,
				     FALSE, 0);

		mpeg_flags = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(mpeg_flags), 0.0);
		gtk_label_set_yalign(GTK_LABEL(mpeg_flags), 0.0);
		gtk_label_set_justify(GTK_LABEL(mpeg_flags), GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(mpeg_box), mpeg_flags, FALSE, 0);

		mpeg_fileinfo = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(mpeg_fileinfo), 0.0);
		gtk_label_set_yalign(GTK_LABEL(mpeg_fileinfo), 0.0);
		gtk_label_set_justify(GTK_LABEL(mpeg_fileinfo),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(mpeg_box), mpeg_fileinfo, FALSE, 0);

		gtk_window_present(GTK_WINDOW(window));
	}

	if (current_filename)
		g_free(current_filename);
	current_filename = g_strdup(filename);

	title = g_strdup_printf(_("File Info - %s"), g_basename(filename));
	gtk_window_set_title(GTK_WINDOW(window), title);
	g_free(title);

	gtk_editable_set_text(GTK_EDITABLE(filename_entry), filename);
	gtk_editable_set_position(GTK_EDITABLE(filename_entry), -1);

	title = g_strdup(g_basename(filename));
	if ((tmp = strrchr(title, '.')) != NULL)
		*tmp = '\0';
	gtk_editable_set_text(GTK_EDITABLE(title_entry), title);
	g_free(title);

	gtk_editable_set_text(GTK_EDITABLE(artist_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(album_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(year_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(tracknum_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(comment_entry), "");
	genre_select_index(genre_find_index(genre_list, 0xff));
	gtk_label_set_text(GTK_LABEL(mpeg_level), "MPEG ?, layer ?");
	gtk_label_set_text(GTK_LABEL(mpeg_bitrate), "");
	gtk_label_set_text(GTK_LABEL(mpeg_samplerate), "");
	gtk_label_set_text(GTK_LABEL(mpeg_flags), "");
	gtk_label_set_text(GTK_LABEL(mpeg_fileinfo), "");

	if (!strncasecmp(filename, "http://", 7))
	{
		file_info_http(filename);
		return;
	}

	gtk_widget_set_sensitive(id3_frame, TRUE);

	if ((fh = fopen(current_filename, "rb")) != NULL)
	{
		struct frame frm;
		gboolean id3_found = FALSE;
		struct id3v2tag_t *id3v2 = NULL;
		guint8 *buf;
		double tpf;
		int pos;
		xing_header_t xing_header;
		guint32 num_frames;

		if (!mpg123_cfg.disable_id3v2)
			id3v2 = mpg123_file_info_get_id3v2(fh);

		fseek(fh, -sizeof (tag), SEEK_END);
		if (fread(&tag, 1, sizeof (tag), fh) == sizeof (tag))
		{
			if (!strncmp(tag.tag, "TAG", 3))
			{
				id3_found = TRUE;
				set_entry_tag(GTK_ENTRY(title_entry), tag.title, 30);
				set_entry_tag(GTK_ENTRY(artist_entry), tag.artist, 30);
				set_entry_tag(GTK_ENTRY(album_entry), tag.album, 30);
				set_entry_tag(GTK_ENTRY(year_entry), tag.year, 4);
				if (tag.u.v1_1.__zero == 0 && tag.u.v1_1.track_number > 0)
				{
					set_entry_tag(GTK_ENTRY(comment_entry),
						      tag.u.v1_1.comment, 28);
					file_info_set_int(tracknum_entry,
							  tag.u.v1_1.track_number);
				}
				else
				{
					set_entry_tag(GTK_ENTRY(comment_entry),
						      tag.u.v1_0.comment, 30);
					gtk_editable_set_text(GTK_EDITABLE(tracknum_entry), "");
				}
				genre_select_index(genre_find_index(genre_list, tag.genre));
			}
		}
		if (id3v2)
		{
			file_info_set_text(title_entry, id3v2->title);
			file_info_set_text(artist_entry, id3v2->artist);
			file_info_set_text(album_entry, id3v2->album);
			file_info_set_text(comment_entry, id3v2->comment);
			file_info_set_int(year_entry, id3v2->year);
			file_info_set_int(tracknum_entry, id3v2->track_number);
			if (id3v2->genre)
				genre_select_index(genre_find_name_index(
					genre_list, id3v2->genre));
			mpg123_id3v2_destroy(id3v2);
		}
		rewind(fh);

		if (!mpg123_get_first_frame(fh, &frm, &buf))
		{
			fclose(fh);
			return;
		}

		tpf = mpg123_compute_tpf(&frm);
		set_mpeg_level_label(frm.mpeg25, frm.lsf, frm.lay);
		pos = ftell(fh);
		fseek(fh, 0, SEEK_END);
		if (mpg123_get_xing_header(&xing_header, buf))
		{
			num_frames = xing_header.frames;
			label_set_text(mpeg_bitrate,
				       _("Bitrate: Variable,\n"
					 "avg. bitrate: %d kb/s"),
				       (int)((xing_header.bytes * 8) /
					     (tpf * xing_header.frames * 1000)));
		}
		else
		{
			num_frames = ((ftell(fh) - pos - (id3_found ? 128 : 0)) /
				      mpg123_compute_bpf(&frm)) + 1;
			label_set_text(mpeg_bitrate,
				       _("Bitrate: %d kb/s"),
				       tabsel_123[frm.lsf][frm.lay - 1][frm.bitrate_index]);
		}
		label_set_text(mpeg_samplerate, _("Samplerate: %d Hz"),
			       mpg123_freqs[frm.sampling_frequency]);
		label_set_text(mpeg_flags, _("%s\nError protection: %s\n"
					     "Copyright: %s\nOriginal: %s\n"
					     "Emphasis: %s"),
			       channel_mode_name(frm.mode),
			       bool_label[frm.error_protection],
			       bool_label[frm.copyright], bool_label[frm.original],
			       emphasis[frm.emphasis]);
		label_set_text(mpeg_fileinfo, _("%d frames\nFilesize: %lu B"),
			       num_frames, ftell(fh));
		g_free(buf);
		fclose(fh);
	}
}
