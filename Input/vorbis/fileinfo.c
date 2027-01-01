/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2002  Haavard Kvaalen
 *  Copyright (C) 2001, Jorn Baayen <jorn@nl.linux.org>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 */

#include "config.h"
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <pthread.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <ogg/ogg.h>
#include <vorbis/codec.h>

#include "libxmms/util.h"
#include "libxmms/charset.h"
#include "libxmms/work.h"
#include <xmms/i18n.h>

#include "editor.h"
#include "vcedit.h"
#include "fileinfo_probe.h"
#include <X11/Xlib.h>
#include "xmms/widget.h"
#include "xmms/util_dialog.h"

static struct vte_struct {
	FILE *in;
	gchar *filename;
} vte;

static void fail(gchar *error);

static GtkWidget *vorbis_fileinfo_entry_new(gint max_length);
static void save_cb(GtkWidget * w, gpointer data);
static void remove_cb(GtkWidget * w, gpointer data);
static gint init_files(vcedit_state *state);
static gint close_files(vcedit_state *state);

extern pthread_mutex_t vf_mutex;
static GtkWidget *window = NULL;
static XmmsWork *probe_work;

static GtkWidget *title_entry, *album_entry, *performer_entry;
static GtkWidget *tracknumber_entry, *date_entry;
static GtkWidget *genre_combo, *user_comment_entry;
#ifdef ALL_VORBIS_TAGS
static GtkWidget *description_entry, *version_entry, *isrc_entry;
static GtkWidget *copyright_entry, *organization_entry, *location_entry;
#endif
static GtkWidget *rg_track_entry, *rg_album_entry, *rg_track_peak_entry, *rg_album_peak_entry;
static GtkWidget *rg_track_label, *rg_album_label, *rg_track_peak_label, *rg_album_peak_label;
static GtkWidget *rg_show_button;

static GtkWidget *bitrate_label, *avgbitrate_label, *rate_label;
static GtkWidget *channel_label, *length_label, *filesize_label;
static GtkWidget *replaygain_label, *audiophilegain_label, *peak_label;
static GtkWidget *filename_entry, *tag_frame, *vendor_label;


static const gchar *vorbis_genres[] =
{
	N_("Blues"), N_("Classic Rock"), N_("Country"), N_("Dance"),
	N_("Disco"), N_("Funk"), N_("Grunge"), N_("Hip-Hop"),
	N_("Jazz"), N_("Metal"), N_("New Age"), N_("Oldies"),
	N_("Other"), N_("Pop"), N_("R&B"), N_("Rap"), N_("Reggae"),
	N_("Rock"), N_("Techno"), N_("Industrial"), N_("Alternative"),
	N_("Ska"), N_("Death Metal"), N_("Pranks"), N_("Soundtrack"),
	N_("Euro-Techno"), N_("Ambient"), N_("Trip-Hop"), N_("Vocal"),
	N_("Jazz+Funk"), N_("Fusion"), N_("Trance"), N_("Classical"),
	N_("Instrumental"), N_("Acid"), N_("House"), N_("Game"),
	N_("Sound Clip"), N_("Gospel"), N_("Noise"), N_("AlternRock"),
	N_("Bass"), N_("Soul"), N_("Punk"), N_("Space"),
	N_("Meditative"), N_("Instrumental Pop"),
	N_("Instrumental Rock"), N_("Ethnic"), N_("Gothic"),
	N_("Darkwave"), N_("Techno-Industrial"), N_("Electronic"),
	N_("Pop-Folk"), N_("Eurodance"), N_("Dream"),
	N_("Southern Rock"), N_("Comedy"), N_("Cult"),
	N_("Gangsta Rap"), N_("Top 40"), N_("Christian Rap"),
	N_("Pop/Funk"), N_("Jungle"), N_("Native American"),
	N_("Cabaret"), N_("New Wave"), N_("Psychedelic"), N_("Rave"),
	N_("Showtunes"), N_("Trailer"), N_("Lo-Fi"), N_("Tribal"),
	N_("Acid Punk"), N_("Acid Jazz"), N_("Polka"), N_("Retro"),
	N_("Musical"), N_("Rock & Roll"), N_("Hard Rock"), N_("Folk"),
	N_("Folk/Rock"), N_("National Folk"), N_("Swing"),
	N_("Fast-Fusion"), N_("Bebob"), N_("Latin"), N_("Revival"),
	N_("Celtic"), N_("Bluegrass"), N_("Avantgarde"),
	N_("Gothic Rock"), N_("Progressive Rock"),
	N_("Psychedelic Rock"), N_("Symphonic Rock"), N_("Slow Rock"),
	N_("Big Band"), N_("Chorus"), N_("Easy Listening"),
	N_("Acoustic"), N_("Humour"), N_("Speech"), N_("Chanson"),
	N_("Opera"), N_("Chamber Music"), N_("Sonata"), N_("Symphony"),
	N_("Booty Bass"), N_("Primus"), N_("Porn Groove"),
	N_("Satire"), N_("Slow Jam"), N_("Club"), N_("Tango"),
	N_("Samba"), N_("Folklore"), N_("Ballad"), N_("Power Ballad"),
	N_("Rhythmic Soul"), N_("Freestyle"), N_("Duet"),
	N_("Punk Rock"), N_("Drum Solo"), N_("A Cappella"),
	N_("Euro-House"), N_("Dance Hall"), N_("Goa"),
	N_("Drum & Bass"), N_("Club-House"), N_("Hardcore"),
	N_("Terror"), N_("Indie"), N_("BritPop"), N_("Negerpunk"),
	N_("Polsk Punk"), N_("Beat"), N_("Christian Gangsta Rap"),
	N_("Heavy Metal"), N_("Black Metal"), N_("Crossover"),
	N_("Contemporary Christian"), N_("Christian Rock"),
	N_("Merengue"), N_("Salsa"), N_("Thrash Metal"),
	N_("Anime"), N_("JPop"), N_("Synthpop")
};

static void set_comment(vorbis_comment *vc, const char *label,
                        const char *text)
{
	gchar *trimmed = g_strdup(text ? text : "");

	g_strstrip(trimmed);
	if (!*trimmed)
	{
		g_free(trimmed);
		vcedit_remove_comment(vc, label);
		return;
	}
	gchar *utf8 = xmms_charset_to_utf8(trimmed);

	vcedit_set_comment(vc, label, utf8 && *utf8 ? utf8 : trimmed);
	g_free(utf8);
	g_free(trimmed);
}

static gboolean replaygain_field_empty(const char *value)
{
	while (*value && g_ascii_isspace((guchar)*value))
		value++;
	return !*value;
}

static gboolean replaygain_fields_valid(const char *track_gain,
                                        const char *album_gain,
                                        const char *track_peak,
                                        const char *album_peak)
{
	return (replaygain_field_empty(track_gain) ||
		vcedit_gain_valid(track_gain)) &&
		(replaygain_field_empty(album_gain) ||
		 vcedit_gain_valid(album_gain)) &&
		(replaygain_field_empty(track_peak) ||
		 vcedit_peak_valid(track_peak)) &&
		(replaygain_field_empty(album_peak) ||
		 vcedit_peak_valid(album_peak));
}

static GtkWidget *vorbis_fileinfo_entry_new(gint max_length)
{
	GtkWidget *entry = gtk_entry_new();

	gtk_entry_set_max_length(GTK_ENTRY(entry), max_length);
	return entry;
}

static void fail(char *error)
{
	char *errorstring;
	errorstring = g_strdup_printf(_("An error occurred:\n%s"), error);

	xmms_show_message(_("Error!"), errorstring, _("OK"), FALSE, NULL, NULL);

	g_free(errorstring);
	return;
}


static void save_cb(GtkWidget * w, gpointer data)
{
	gchar *track_name, *performer, *album_name, *date, *track_number;
	gchar *genre, *user_comment;
#ifdef ALL_VORBIS_TAGS
	gchar *description, *version, *isrc, *copyright, *organization;
	gchar *location;
#endif
	gchar *rg_track_gain, *rg_album_gain, *rg_track_peak, *rg_album_peak;
	vcedit_state *state;
	vorbis_comment *comment;

	if (!g_strncasecmp(vte.filename, "http://", 7))
		return;

	track_name = gtk_editable_get_text(GTK_EDITABLE(title_entry));
	performer = gtk_editable_get_text(GTK_EDITABLE(performer_entry));
	album_name = gtk_editable_get_text(GTK_EDITABLE(album_entry));
	track_number = gtk_editable_get_text(GTK_EDITABLE(tracknumber_entry));
	genre = gtk_editable_get_text(GTK_EDITABLE(genre_combo));
	date = gtk_editable_get_text(GTK_EDITABLE(date_entry));
	user_comment = gtk_editable_get_text(GTK_EDITABLE(user_comment_entry));
#ifdef ALL_VORBIS_TAGS
	location = gtk_editable_get_text(GTK_EDITABLE(location_entry));
	description = gtk_editable_get_text(GTK_EDITABLE(description_entry));
	version = gtk_editable_get_text(GTK_EDITABLE(version_entry));
	isrc = gtk_editable_get_text(GTK_EDITABLE(isrc_entry));
	organization = gtk_editable_get_text(GTK_EDITABLE(organization_entry));
	copyright = gtk_editable_get_text(GTK_EDITABLE(copyright_entry));
#endif
	rg_track_gain = gtk_editable_get_text(GTK_EDITABLE(rg_track_entry));
	rg_album_gain = gtk_editable_get_text(GTK_EDITABLE(rg_album_entry));
	rg_track_peak = gtk_editable_get_text(GTK_EDITABLE(rg_track_peak_entry));
	rg_album_peak = gtk_editable_get_text(GTK_EDITABLE(rg_album_peak_entry));

	if (!replaygain_fields_valid(rg_track_gain, rg_album_gain,
				     rg_track_peak, rg_album_peak))
	{
		fail(_("Failed to modify tag"));
		return;
	}

	state = vcedit_new_state();

	pthread_mutex_lock(&vf_mutex);
	if(init_files(state) < 0)
	{
		fail(_("Failed to modify tag"));
		goto close;
	}

	comment = vcedit_comments(state);

	set_comment(comment, "title", track_name);
	set_comment(comment, "artist", performer);
	set_comment(comment, "album", album_name);
	set_comment(comment, "tracknumber", track_number);
	set_comment(comment, "genre", genre);
	set_comment(comment, "date", date);
	set_comment(comment, "comment", user_comment);

#ifdef ALL_VORBIS_TAGS
	set_comment(comment, "location", location);
	set_comment(comment, "description", description);
	set_comment(comment, "version", version);
	set_comment(comment, "isrc", isrc);
	set_comment(comment, "organization", organization);
	set_comment(comment, "copyright", copyright);
#endif
	set_comment(comment, "replaygain_track_gain", rg_track_gain);
	set_comment(comment, "replaygain_album_gain", rg_album_gain);
	set_comment(comment, "replaygain_track_peak", rg_track_peak);
	set_comment(comment, "replaygain_album_peak", rg_album_peak);

	if (close_files(state) < 0)
		fail(_("Failed to modify tag"));

close:
	vcedit_clear(state);
	pthread_mutex_unlock(&vf_mutex);
	gtk_window_destroy(GTK_WINDOW(window));
}

static void remove_cb(GtkWidget * w, gpointer data)
{
	vcedit_state *state;
	vorbis_comment *comment;

	if (!g_strncasecmp(vte.filename, "http://", 7))
		return;

	state = vcedit_new_state();

	pthread_mutex_lock(&vf_mutex);
	if (init_files(state) < 0)
	{
		fail(_("Failed to modify tag"));
		goto close;
	}

	comment = vcedit_comments(state);

	vcedit_remove_all_comments(comment);

	if (close_files(state) < 0)
		fail(_("Failed to modify tag"));

close:
	vcedit_clear(state);
	pthread_mutex_unlock(&vf_mutex);
	gtk_window_destroy(GTK_WINDOW(window));
}

static void rg_show_cb(GtkWidget * w, gpointer data)
{
	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(rg_show_button)))
	{
		gtk_widget_show(rg_track_label);
		gtk_widget_show(rg_track_entry);
		gtk_widget_show(rg_album_label);
		gtk_widget_show(rg_album_entry);
		gtk_widget_show(rg_track_peak_label);
		gtk_widget_show(rg_track_peak_entry);
		gtk_widget_show(rg_album_peak_label);
		gtk_widget_show(rg_album_peak_entry);
	}
	else
	{
		gtk_widget_hide(rg_track_label);
		gtk_widget_hide(rg_track_entry);
		gtk_widget_hide(rg_album_label);
		gtk_widget_hide(rg_album_entry);
		gtk_widget_hide(rg_track_peak_label);
		gtk_widget_hide(rg_track_peak_entry);
		gtk_widget_hide(rg_album_peak_label);
		gtk_widget_hide(rg_album_peak_entry);
	}
}

static gint init_files(vcedit_state *state)
{
	if ((vte.in = fopen(vte.filename, "rb")) == NULL)
		return -1;

	if (vcedit_open(state, vte.in) < 0)
	{
		fclose(vte.in);
		return -1;
	}
	return 0;
}

static gint close_files(vcedit_state *state)
{
	int retval = 0, ofh;
	char *tmpfn;
	FILE* out;

	tmpfn = g_strdup_printf("%s.XXXXXX", vte.filename);

	if ((ofh = mkstemp(tmpfn)) < 0)
	{
		g_free(tmpfn);
		fclose(vte.in);
		return -1;
	}

	if ((out = fdopen(ofh, "wb")) == NULL)
	{
		close(ofh);
		remove(tmpfn);
		g_free(tmpfn);
		fclose(vte.in);
		return -1;
	}

	if (vcedit_write(state, out) < 0)
	{
		g_warning("vcedit_write: %s", state->lasterror);
		retval = -1;
	}

	fclose(vte.in);

	if (fclose(out) != 0)
		retval = -1;

	if (retval < 0 || rename(tmpfn, vte.filename) < 0)
	{
		remove(tmpfn);
		retval = -1;
	}

	g_free(tmpfn);
	return retval;
}


static void label_set_text(GtkWidget * label, char *str, ...)
{
	va_list args;
	gchar *tempstr;

	va_start(args, str);
	tempstr = g_strdup_vprintf(str, args);
	va_end(args);

	gtk_label_set_text(GTK_LABEL(label), tempstr);
	g_free(tempstr);
}

static void set_busy(gboolean busy)
{
	if (window)
		g_object_set_data(G_OBJECT(window), "file-info-busy",
				  busy ? GINT_TO_POINTER(1) : NULL);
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

static void file_info_destroyed(GtkWidget * widget, gpointer data)
{
	cancel_probe();
	g_free(vte.filename);
	vte.filename = NULL;
	*(GtkWidget **) data = NULL;
}

static void reset_file_info_fields(const gchar *filename)
{
	gchar *title = g_strdup_printf(_("File Info - %s"),
				       g_basename(filename));

	gtk_window_set_title(GTK_WINDOW(window), title);
	g_free(title);
	gtk_editable_set_text(GTK_EDITABLE(filename_entry), filename);
	gtk_editable_set_position(GTK_EDITABLE(filename_entry), -1);
	gtk_editable_set_text(GTK_EDITABLE(title_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(performer_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(album_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(user_comment_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(genre_combo), "");
	gtk_editable_set_text(GTK_EDITABLE(tracknumber_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(date_entry), "");
#ifdef ALL_VORBIS_TAGS
	gtk_editable_set_text(GTK_EDITABLE(version_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(description_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(organization_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(copyright_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(isrc_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(location_entry), "");
#endif
	gtk_editable_set_text(GTK_EDITABLE(rg_track_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(rg_album_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(rg_track_peak_entry), "");
	gtk_editable_set_text(GTK_EDITABLE(rg_album_peak_entry), "");
	gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_show_button), FALSE);
	rg_show_cb(rg_show_button, NULL);
}

static void apply_vorbis_info(const VorbisFileInfoResult *info)
{
	label_set_text(bitrate_label, _("Nominal bitrate: %d kbps"),
		       info->bitrate);
	label_set_text(avgbitrate_label, _("Average bitrate: %.1f kbps"),
		       ((float) info->avgbitrate) / 1000);
	label_set_text(rate_label, _("Samplerate: %d Hz"), info->rate);
	label_set_text(channel_label, _("Channels: %d"), info->channels);
	label_set_text(length_label, _("Length: %d:%.2d"), info->minutes,
		       info->seconds);
	label_set_text(filesize_label, _("File size: %d B"), info->filesize);
	label_set_text(vendor_label, _("Vendor: %s"), info->vendor);
	gtk_editable_set_text(GTK_EDITABLE(title_entry), info->track_name);
	gtk_editable_set_text(GTK_EDITABLE(performer_entry), info->performer);
	gtk_editable_set_text(GTK_EDITABLE(album_entry), info->album_name);
	gtk_editable_set_text(GTK_EDITABLE(user_comment_entry),
			     info->user_comment);
	gtk_editable_set_text(GTK_EDITABLE(genre_combo), info->genre);
	gtk_editable_set_text(GTK_EDITABLE(tracknumber_entry),
			     info->track_number);
	gtk_editable_set_text(GTK_EDITABLE(date_entry), info->date);
#ifdef ALL_VORBIS_TAGS
	gtk_editable_set_text(GTK_EDITABLE(version_entry), info->version);
	gtk_editable_set_text(GTK_EDITABLE(description_entry),
			     info->description);
	gtk_editable_set_text(GTK_EDITABLE(organization_entry),
			     info->organization);
	gtk_editable_set_text(GTK_EDITABLE(copyright_entry),
			     info->copyright);
	gtk_editable_set_text(GTK_EDITABLE(isrc_entry), info->isrc);
	gtk_editable_set_text(GTK_EDITABLE(location_entry), info->location);
#endif
	gtk_editable_set_text(GTK_EDITABLE(rg_track_entry),
			     info->rg_track_gain);
	gtk_editable_set_text(GTK_EDITABLE(rg_album_entry),
			     info->rg_album_gain);
	gtk_editable_set_text(GTK_EDITABLE(rg_track_peak_entry),
			     info->rg_track_peak);
	gtk_editable_set_position(GTK_EDITABLE(rg_track_peak_entry), -1);
	gtk_editable_set_text(GTK_EDITABLE(rg_album_peak_entry),
			     info->rg_album_peak);
	gtk_editable_set_position(GTK_EDITABLE(rg_album_peak_entry), -1);
	if (*info->rg_track_gain == '\0' && *info->rg_album_gain == '\0' &&
	    *info->rg_track_peak == '\0' && *info->rg_album_peak == '\0')
	{
		gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_show_button),
					    FALSE);
		rg_show_cb(rg_show_button, NULL);
	}
	else
		gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_show_button),
					    TRUE);
}

static gpointer file_info_run(gpointer data, GCancellable *cancel)
{
	return vorbis_file_info_probe(data, cancel);
}

static void file_info_done(gpointer result, gpointer data)
{
	XmmsWork *work = data;

	if (window)
	{
		set_busy(FALSE);
		if (result)
			apply_vorbis_info(result);
	}
	if (probe_work == work)
	{
		probe_work = NULL;
		xmms_work_free(work);
	}
}


void vorbis_file_info_box(char *fn)
{
	XmmsWork *work;

	cancel_probe();
	g_free(vte.filename);
	vte.filename = g_strdup(fn);

	if (!window)
	{
		GtkWidget *info_frame, *info_box;
		GtkWidget *hbox, *label, *filename_hbox, *vbox, *left_vbox;
		GtkWidget *table, *bbox, *cancel_button;
		GtkWidget *save_button, *remove_button;

		window = gtk_window_new();
		gtk_widget_set_name(window, "vorbis-file-info");
		xmms_work_track_window(window);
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
		filename_entry = gtk_entry_new();
		gtk_editable_set_editable(GTK_EDITABLE(filename_entry), FALSE);
		xmms_box_pack_start(GTK_BOX(filename_hbox), filename_entry, TRUE, 0);

		hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		xmms_box_pack_start(GTK_BOX(vbox), hbox, FALSE, 0);

		left_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
		xmms_box_pack_start(GTK_BOX(hbox), left_vbox, FALSE, 0);

		tag_frame = gtk_frame_new(_("Ogg Vorbis Tag:"));
		xmms_box_pack_start(GTK_BOX(left_vbox), tag_frame, FALSE, 0);

		table = gtk_grid_new();
		gtk_widget_set_margin_start(table, 5);
		gtk_widget_set_margin_end(table, 5);
		gtk_widget_set_margin_top(table, 5);
		gtk_widget_set_margin_bottom(table, 5);
		gtk_frame_set_child(GTK_FRAME(tag_frame), table);

		label = gtk_label_new(_("Title:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 0, 1, 1);

		title_entry = gtk_entry_new();
		gtk_widget_set_name(title_entry, "vorbis-title");
				gtk_widget_set_hexpand(title_entry, TRUE);
		gtk_widget_set_vexpand(title_entry, TRUE);
		gtk_widget_set_margin_start(title_entry, 0);
		gtk_widget_set_margin_end(title_entry, 0);
		gtk_widget_set_margin_top(title_entry, 5);
		gtk_widget_set_margin_bottom(title_entry, 5);
		gtk_grid_attach(GTK_GRID(table), title_entry, 1, 0, 3, 1);

		label = gtk_label_new(_("Artist:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 1, 1, 1);

		performer_entry = gtk_entry_new();
		gtk_widget_set_name(performer_entry, "vorbis-artist");
				gtk_widget_set_hexpand(performer_entry, TRUE);
		gtk_widget_set_vexpand(performer_entry, TRUE);
		gtk_widget_set_margin_start(performer_entry, 0);
		gtk_widget_set_margin_end(performer_entry, 0);
		gtk_widget_set_margin_top(performer_entry, 5);
		gtk_widget_set_margin_bottom(performer_entry, 5);
		gtk_grid_attach(GTK_GRID(table), performer_entry, 1, 1, 3, 1);

		label = gtk_label_new(_("Album:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 2, 1, 1);

		album_entry = gtk_entry_new();
		gtk_widget_set_name(album_entry, "vorbis-album");
				gtk_widget_set_hexpand(album_entry, TRUE);
		gtk_widget_set_vexpand(album_entry, TRUE);
		gtk_widget_set_margin_start(album_entry, 0);
		gtk_widget_set_margin_end(album_entry, 0);
		gtk_widget_set_margin_top(album_entry, 5);
		gtk_widget_set_margin_bottom(album_entry, 5);
		gtk_grid_attach(GTK_GRID(table), album_entry, 1, 2, 3, 1);

		label = gtk_label_new(_("Comment:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 3, 1, 1);

		user_comment_entry = gtk_entry_new();
		gtk_widget_set_name(user_comment_entry, "vorbis-comment");
				gtk_widget_set_hexpand(user_comment_entry, TRUE);
		gtk_widget_set_vexpand(user_comment_entry, TRUE);
		gtk_widget_set_margin_start(user_comment_entry, 0);
		gtk_widget_set_margin_end(user_comment_entry, 0);
		gtk_widget_set_margin_top(user_comment_entry, 5);
		gtk_widget_set_margin_bottom(user_comment_entry, 5);
		gtk_grid_attach(GTK_GRID(table), user_comment_entry, 1, 3, 3, 1);

		label = gtk_label_new(_("Date:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 4, 1, 1);

		date_entry = gtk_entry_new();
		gtk_widget_set_size_request(date_entry, 60, -1);
				gtk_widget_set_hexpand(date_entry, TRUE);
		gtk_widget_set_vexpand(date_entry, TRUE);
		gtk_widget_set_margin_start(date_entry, 0);
		gtk_widget_set_margin_end(date_entry, 0);
		gtk_widget_set_margin_top(date_entry, 5);
		gtk_widget_set_margin_bottom(date_entry, 5);
		gtk_grid_attach(GTK_GRID(table), date_entry, 1, 4, 1, 1);

		label = gtk_label_new(_("Track number:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 2, 4, 1, 1);

		tracknumber_entry = vorbis_fileinfo_entry_new(4);
		gtk_widget_set_name(tracknumber_entry, "vorbis-track");
		gtk_widget_set_size_request(tracknumber_entry, 20, -1);
				gtk_widget_set_hexpand(tracknumber_entry, TRUE);
		gtk_widget_set_vexpand(tracknumber_entry, TRUE);
		gtk_widget_set_margin_start(tracknumber_entry, 0);
		gtk_widget_set_margin_end(tracknumber_entry, 0);
		gtk_widget_set_margin_top(tracknumber_entry, 5);
		gtk_widget_set_margin_bottom(tracknumber_entry, 5);
		gtk_grid_attach(GTK_GRID(table), tracknumber_entry, 3, 4, 1, 1);

		label = gtk_label_new(_("Genre:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 5, 1, 1);

		genre_combo = gtk_entry_new();
				gtk_widget_set_hexpand(genre_combo, TRUE);
		gtk_widget_set_vexpand(genre_combo, TRUE);
		gtk_widget_set_margin_start(genre_combo, 0);
		gtk_widget_set_margin_end(genre_combo, 0);
		gtk_widget_set_margin_top(genre_combo, 5);
		gtk_widget_set_margin_bottom(genre_combo, 5);
		gtk_grid_attach(GTK_GRID(table), genre_combo, 1, 5, 3, 1);

#ifdef ALL_VORBIS_TAGS
		label = gtk_label_new(_("Description:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 6, 1, 1);

		description_entry = gtk_entry_new();
				gtk_widget_set_hexpand(description_entry, TRUE);
		gtk_widget_set_vexpand(description_entry, TRUE);
		gtk_widget_set_margin_start(description_entry, 0);
		gtk_widget_set_margin_end(description_entry, 0);
		gtk_widget_set_margin_top(description_entry, 5);
		gtk_widget_set_margin_bottom(description_entry, 5);
		gtk_grid_attach(GTK_GRID(table), description_entry, 1, 6, 3, 1);

		label = gtk_label_new(_("Location:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 7, 1, 1);

		location_entry = gtk_entry_new();
				gtk_widget_set_hexpand(location_entry, TRUE);
		gtk_widget_set_vexpand(location_entry, TRUE);
		gtk_widget_set_margin_start(location_entry, 0);
		gtk_widget_set_margin_end(location_entry, 0);
		gtk_widget_set_margin_top(location_entry, 5);
		gtk_widget_set_margin_bottom(location_entry, 5);
		gtk_grid_attach(GTK_GRID(table), location_entry, 1, 7, 3, 1);

		label = gtk_label_new(_("Version:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 8, 1, 1);

		version_entry = gtk_entry_new();
		gtk_widget_set_size_request(version_entry, 60, -1);
				gtk_widget_set_hexpand(version_entry, TRUE);
		gtk_widget_set_vexpand(version_entry, TRUE);
		gtk_widget_set_margin_start(version_entry, 0);
		gtk_widget_set_margin_end(version_entry, 0);
		gtk_widget_set_margin_top(version_entry, 5);
		gtk_widget_set_margin_bottom(version_entry, 5);
		gtk_grid_attach(GTK_GRID(table), version_entry, 1, 8, 1, 1);

		label = gtk_label_new(_("ISRC number:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 2, 8, 1, 1);

		isrc_entry = gtk_entry_new();
		gtk_widget_set_size_request(isrc_entry, 20, -1);
				gtk_widget_set_hexpand(isrc_entry, TRUE);
		gtk_widget_set_vexpand(isrc_entry, TRUE);
		gtk_widget_set_margin_start(isrc_entry, 0);
		gtk_widget_set_margin_end(isrc_entry, 0);
		gtk_widget_set_margin_top(isrc_entry, 5);
		gtk_widget_set_margin_bottom(isrc_entry, 5);
		gtk_grid_attach(GTK_GRID(table), isrc_entry, 3, 8, 1, 1);

		label = gtk_label_new(_("Organization:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 9, 1, 1);

		organization_entry = gtk_entry_new();
				gtk_widget_set_hexpand(organization_entry, TRUE);
		gtk_widget_set_vexpand(organization_entry, TRUE);
		gtk_widget_set_margin_start(organization_entry, 0);
		gtk_widget_set_margin_end(organization_entry, 0);
		gtk_widget_set_margin_top(organization_entry, 5);
		gtk_widget_set_margin_bottom(organization_entry, 5);
		gtk_grid_attach(GTK_GRID(table), organization_entry, 1, 9, 3, 1);

		label = gtk_label_new(_("Copyright:"));
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_yalign(GTK_LABEL(label), 0.5);
				gtk_widget_set_margin_start(label, 5);
		gtk_widget_set_margin_end(label, 5);
		gtk_widget_set_margin_top(label, 5);
		gtk_widget_set_margin_bottom(label, 5);
		gtk_grid_attach(GTK_GRID(table), label, 0, 10, 1, 1);

		copyright_entry = gtk_entry_new();
				gtk_widget_set_hexpand(copyright_entry, TRUE);
		gtk_widget_set_vexpand(copyright_entry, TRUE);
		gtk_widget_set_margin_start(copyright_entry, 0);
		gtk_widget_set_margin_end(copyright_entry, 0);
		gtk_widget_set_margin_top(copyright_entry, 5);
		gtk_widget_set_margin_bottom(copyright_entry, 5);
		gtk_grid_attach(GTK_GRID(table), copyright_entry, 1, 10, 3, 1);
#endif

		rg_show_button = gtk_check_button_new_with_label(_("ReplayGain Settings:"));
		g_signal_connect(rg_show_button, "toggled",
				   G_CALLBACK(rg_show_cb), NULL);
				gtk_widget_set_margin_start(rg_show_button, 5);
		gtk_widget_set_margin_end(rg_show_button, 5);
		gtk_widget_set_margin_top(rg_show_button, 5);
		gtk_widget_set_margin_bottom(rg_show_button, 5);
		gtk_grid_attach(GTK_GRID(table), rg_show_button, 0, 11, 2, 1);


		rg_track_label = gtk_label_new(_("Track gain:"));
		gtk_label_set_xalign(GTK_LABEL(rg_track_label), 1);
		gtk_label_set_yalign(GTK_LABEL(rg_track_label), 0.5);
				gtk_widget_set_margin_start(rg_track_label, 5);
		gtk_widget_set_margin_end(rg_track_label, 5);
		gtk_widget_set_margin_top(rg_track_label, 5);
		gtk_widget_set_margin_bottom(rg_track_label, 5);
		gtk_grid_attach(GTK_GRID(table), rg_track_label, 2, 11, 1, 1);

		rg_track_entry = gtk_entry_new();
				gtk_widget_set_hexpand(rg_track_entry, TRUE);
		gtk_widget_set_vexpand(rg_track_entry, TRUE);
		gtk_widget_set_margin_start(rg_track_entry, 0);
		gtk_widget_set_margin_end(rg_track_entry, 0);
		gtk_widget_set_margin_top(rg_track_entry, 5);
		gtk_widget_set_margin_bottom(rg_track_entry, 5);
		gtk_grid_attach(GTK_GRID(table), rg_track_entry, 3, 11, 1, 1);

		rg_track_peak_label = gtk_label_new(_("Track peak:"));
		gtk_label_set_xalign(GTK_LABEL(rg_track_peak_label), 1);
		gtk_label_set_yalign(GTK_LABEL(rg_track_peak_label), 0.5);
				gtk_widget_set_margin_start(rg_track_peak_label, 5);
		gtk_widget_set_margin_end(rg_track_peak_label, 5);
		gtk_widget_set_margin_top(rg_track_peak_label, 5);
		gtk_widget_set_margin_bottom(rg_track_peak_label, 5);
		gtk_grid_attach(GTK_GRID(table), rg_track_peak_label, 2, 12, 1, 1);

		rg_track_peak_entry = gtk_entry_new();
				gtk_widget_set_hexpand(rg_track_peak_entry, TRUE);
		gtk_widget_set_vexpand(rg_track_peak_entry, TRUE);
		gtk_widget_set_margin_start(rg_track_peak_entry, 0);
		gtk_widget_set_margin_end(rg_track_peak_entry, 0);
		gtk_widget_set_margin_top(rg_track_peak_entry, 5);
		gtk_widget_set_margin_bottom(rg_track_peak_entry, 5);
		gtk_grid_attach(GTK_GRID(table), rg_track_peak_entry, 3, 12, 1, 1);


		rg_album_label = gtk_label_new(_("Album gain:"));
		gtk_label_set_xalign(GTK_LABEL(rg_album_label), 1);
		gtk_label_set_yalign(GTK_LABEL(rg_album_label), 0.5);
				gtk_widget_set_margin_start(rg_album_label, 5);
		gtk_widget_set_margin_end(rg_album_label, 5);
		gtk_widget_set_margin_top(rg_album_label, 5);
		gtk_widget_set_margin_bottom(rg_album_label, 5);
		gtk_grid_attach(GTK_GRID(table), rg_album_label, 2, 13, 1, 1);

		rg_album_entry = gtk_entry_new();
				gtk_widget_set_hexpand(rg_album_entry, TRUE);
		gtk_widget_set_vexpand(rg_album_entry, TRUE);
		gtk_widget_set_margin_start(rg_album_entry, 0);
		gtk_widget_set_margin_end(rg_album_entry, 0);
		gtk_widget_set_margin_top(rg_album_entry, 5);
		gtk_widget_set_margin_bottom(rg_album_entry, 5);
		gtk_grid_attach(GTK_GRID(table), rg_album_entry, 3, 13, 1, 1);

		rg_album_peak_label = gtk_label_new(_("Album peak:"));
		gtk_label_set_xalign(GTK_LABEL(rg_album_peak_label), 1);
		gtk_label_set_yalign(GTK_LABEL(rg_album_peak_label), 0.5);
				gtk_widget_set_margin_start(rg_album_peak_label, 5);
		gtk_widget_set_margin_end(rg_album_peak_label, 5);
		gtk_widget_set_margin_top(rg_album_peak_label, 5);
		gtk_widget_set_margin_bottom(rg_album_peak_label, 5);
		gtk_grid_attach(GTK_GRID(table), rg_album_peak_label, 2, 14, 1, 1);

		rg_album_peak_entry = gtk_entry_new();
				gtk_widget_set_hexpand(rg_album_peak_entry, TRUE);
		gtk_widget_set_vexpand(rg_album_peak_entry, TRUE);
		gtk_widget_set_margin_start(rg_album_peak_entry, 0);
		gtk_widget_set_margin_end(rg_album_peak_entry, 0);
		gtk_widget_set_margin_top(rg_album_peak_entry, 5);
		gtk_widget_set_margin_bottom(rg_album_peak_entry, 5);
		gtk_grid_attach(GTK_GRID(table), rg_album_peak_entry, 3, 14, 1, 1);


		bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
		gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
		gtk_widget_set_halign(bbox, GTK_ALIGN_END);
		xmms_box_pack_start(GTK_BOX(left_vbox), bbox, FALSE, 0);

		save_button = gtk_button_new_with_label(_("Save"));
		gtk_widget_set_name(save_button, "vorbis-save");
		g_signal_connect(save_button, "clicked",
				 G_CALLBACK(save_cb), NULL);
		xmms_box_pack_start(GTK_BOX(bbox), save_button, TRUE, 0);

		remove_button = gtk_button_new_with_label(_("Remove Tag"));
		gtk_widget_set_name(remove_button, "vorbis-remove");
		g_signal_connect(remove_button, "clicked",
				 G_CALLBACK(remove_cb), NULL);
		xmms_box_pack_start(GTK_BOX(bbox), remove_button, TRUE, 0);

		cancel_button = gtk_button_new_with_label(_("Cancel"));
		g_signal_connect_swapped(cancel_button, "clicked",
					 G_CALLBACK(gtk_window_destroy), window);
		xmms_box_pack_start(GTK_BOX(bbox), cancel_button, TRUE, 0);

		info_frame = gtk_frame_new(_("Ogg Vorbis Info:"));
		xmms_box_pack_start(GTK_BOX(hbox), info_frame, FALSE, 0);

		info_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
		gtk_frame_set_child(GTK_FRAME(info_frame), info_box);
		gtk_widget_set_margin_start(info_box, 10);
		gtk_widget_set_margin_end(info_box, 10);
		gtk_widget_set_margin_top(info_box, 10);
		gtk_widget_set_margin_bottom(info_box, 10);
		gtk_box_set_spacing(GTK_BOX(info_box), 0);

		bitrate_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(bitrate_label), 0);
		gtk_label_set_yalign(GTK_LABEL(bitrate_label), 0);
		gtk_label_set_justify(GTK_LABEL(bitrate_label),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), bitrate_label, FALSE, 0);

		avgbitrate_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(avgbitrate_label), 0);
		gtk_label_set_yalign(GTK_LABEL(avgbitrate_label), 0);
		gtk_label_set_justify(GTK_LABEL(avgbitrate_label),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), avgbitrate_label, FALSE, 0);

		rate_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(rate_label), 0);
		gtk_label_set_yalign(GTK_LABEL(rate_label), 0);
		gtk_label_set_justify(GTK_LABEL(rate_label), GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), rate_label, FALSE, 0);

		channel_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(channel_label), 0);
		gtk_label_set_yalign(GTK_LABEL(channel_label), 0);
		gtk_label_set_justify(GTK_LABEL(channel_label),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), channel_label, FALSE, 0);

		length_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(length_label), 0);
		gtk_label_set_yalign(GTK_LABEL(length_label), 0);
		gtk_label_set_justify(GTK_LABEL(length_label),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), length_label, FALSE, 0);

		filesize_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(filesize_label), 0);
		gtk_label_set_yalign(GTK_LABEL(filesize_label), 0);
		gtk_label_set_justify(GTK_LABEL(filesize_label),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), filesize_label, FALSE, 0);

		vendor_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(vendor_label), 0);
		gtk_label_set_yalign(GTK_LABEL(vendor_label), 0);
		gtk_label_set_justify(GTK_LABEL(vendor_label),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), vendor_label, FALSE, 0);

		replaygain_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(replaygain_label), 0);
		gtk_label_set_yalign(GTK_LABEL(replaygain_label), 0);
		gtk_label_set_justify(GTK_LABEL(replaygain_label),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), replaygain_label, FALSE, 0);

		audiophilegain_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(audiophilegain_label), 0);
		gtk_label_set_yalign(GTK_LABEL(audiophilegain_label), 0);
		gtk_label_set_justify(GTK_LABEL(audiophilegain_label),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), audiophilegain_label, FALSE, 0);

		peak_label = gtk_label_new("");
		gtk_label_set_xalign(GTK_LABEL(peak_label), 0);
		gtk_label_set_yalign(GTK_LABEL(peak_label), 0);
		gtk_label_set_justify(GTK_LABEL(peak_label),
				      GTK_JUSTIFY_LEFT);
		xmms_box_pack_start(GTK_BOX(info_box), peak_label, FALSE, 0);

		gtk_window_set_default_widget(GTK_WINDOW(window), save_button);
		gtk_window_present(GTK_WINDOW(window));
	} else
		gtk_window_present(GTK_WINDOW(window));

	if (!g_strncasecmp(vte.filename, "http://", 7))
		gtk_widget_set_sensitive(tag_frame, FALSE);
	else
		gtk_widget_set_sensitive(tag_frame, TRUE);

	gtk_label_set_text(GTK_LABEL(bitrate_label), "");
	gtk_label_set_text(GTK_LABEL(avgbitrate_label), "");
	gtk_label_set_text(GTK_LABEL(rate_label), "");
	gtk_label_set_text(GTK_LABEL(channel_label), "");
	gtk_label_set_text(GTK_LABEL(length_label), "");
	gtk_label_set_text(GTK_LABEL(filesize_label), "");
	gtk_label_set_text(GTK_LABEL(vendor_label), "");
	reset_file_info_fields(vte.filename);

	if (!g_strncasecmp(vte.filename, "http://", 7))
	{
		set_busy(FALSE);
		return;
	}
	set_busy(TRUE);
	{
		gchar *path = g_strdup(vte.filename);

		work = xmms_work_new(NULL);
		if (!xmms_work_submit(work, "dialog.vorbis-file-probe",
				      file_info_run, path, g_free,
				      vorbis_file_info_result_free,
				      file_info_done, work, NULL, NULL))
		{
			g_free(path);
			set_busy(FALSE);
			xmms_work_free(work);
			return;
		}
	}
	probe_work = work;
}
