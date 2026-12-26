#include "prefs_options_private.h"

#include <stdlib.h>

#include "libxmms/util.h"
#include "libxmms/titlestring.h"
#include "prefs_config.h"
#include "prefs_font.h"
#include "i18n.h"

static void rt_toggled(GtkCheckButton *button, gpointer data)
{
	PrefsOptions *options = data;

	if (!gtk_check_button_get_active(button) || options->is_opening)
		return;

	xmms_show_message(
		_("Warning"),
		_("Realtime priority is a way for XMMS to get a higher\n"
		  "priority  for CPU time.  This might give less \"skips\".\n\n"
		  "This requires that XMMS is run with root privileges and\n"
		  "may, although it's very unusual, lock up your computer.\n"
		  "Running XMMS with root privileges might also have other\n"
		  "security implications.\n\n"
		  "Using this feature is not recommended.\n"
		  "To activate this you need to restart XMMS."),
		_("OK"), FALSE, NULL, NULL);
}

static GtkWidget *option_new(PrefsOptions *options, const gchar *key)
{
	struct option_info *info;

	info = g_malloc(sizeof(struct option_info));
	info->button = gtk_check_button_new();
	info->key = key;
	options->option_list = g_list_prepend(options->option_list, info);

	return info->button;
}

static GtkWidget *option_new_with_label(PrefsOptions *options,
					const gchar *key, const char *label)
{
	GtkWidget *button;

	button = option_new(options, key);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(button), label);

	return button;
}

static GtkWidget *radio_new(PrefsOptions *options, const gchar *key,
			    GtkCheckButton *group)
{
	struct option_info *info;
	GtkWidget *button = gtk_check_button_new();

	if (group)
		gtk_check_button_set_group(GTK_CHECK_BUTTON(button), group);
	if (key != NULL)
	{
		info = g_malloc(sizeof(struct option_info));
		info->button = button;
		info->key = key;
		options->option_list = g_list_prepend(options->option_list, info);
	}

	return button;
}

static GtkWidget *radio_new_with_label(PrefsOptions *options,
				       const gchar *key,
				       GtkCheckButton *group,
				       const char *label)
{
	GtkWidget *button;

	button = radio_new(options, key, group);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(button), label);

	return button;
}

static void margins(GtkWidget *widget, gint space)
{
	gtk_widget_set_margin_start(widget, space);
	gtk_widget_set_margin_end(widget, space);
	gtk_widget_set_margin_top(widget, space);
	gtk_widget_set_margin_bottom(widget, space);
}

static GtkWidget *page_scroller(GtkWidget *page)
{
	GtkWidget *scroller = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller),
				       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), page);
	gtk_widget_set_vexpand(scroller, TRUE);
	return scroller;
}
static GtkWidget *section_new(GtkWidget *page, const gchar *title)
{
	GtkWidget *frame = gtk_frame_new(title);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	margins(box, 12);
	gtk_frame_set_child(GTK_FRAME(frame), box);
	gtk_box_append(GTK_BOX(page), frame);
	return box;
}

static GtkWidget *option_to_box(PrefsOptions *options, const gchar *key,
				const char *label, GtkWidget *box)
{
	GtkWidget *button = option_new_with_label(options, key, label);
	gtk_box_append(GTK_BOX(box), button);
	return button;
}

static GtkWidget *check_entry_row(PrefsOptions *options, const gchar *key,
				  const char *label, GtkWidget *box,
				  const char *suffix, gint max_length,
				  GtkWidget **entry_out)
{
	GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GtkWidget *check = option_new_with_label(options, key, label);
	GtkWidget *entry = gtk_entry_new();

	gtk_entry_set_max_length(GTK_ENTRY(entry), max_length);
	gtk_editable_set_width_chars(GTK_EDITABLE(entry), 4);
	gtk_editable_set_max_width_chars(GTK_EDITABLE(entry), 4);
	gtk_entry_set_input_purpose(GTK_ENTRY(entry), GTK_INPUT_PURPOSE_DIGITS);
	gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(entry, GTK_ALIGN_CENTER);
	gtk_widget_set_hexpand(entry, FALSE);
	gtk_widget_set_size_request(entry, 64, -1);
	gtk_box_append(GTK_BOX(row), check);
	gtk_box_append(GTK_BOX(row), entry);
	gtk_box_append(GTK_BOX(row), gtk_label_new(suffix));
	gtk_box_append(GTK_BOX(box), row);
	if (entry_out)
		*entry_out = entry;
	return check;
}

static GtkWidget *build_options_page(PrefsOptions *options)
{
	GtkWidget *page, *box, *row, *label, *opt;
	GtkWidget *info_box, *gi_box, *giop, *giod, *giol;
	GtkAdjustment *mouse_adj;
	gint mouse_change;

	page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);

	box = section_new(page, _("Playback"));
	info_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	label = gtk_label_new(_("Read song information"));
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_box_append(GTK_BOX(info_box), label);
	gi_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_margin_start(gi_box, 18);
	giop = radio_new_with_label(options, NULL, NULL,
				    _("When playback starts"));
	gtk_widget_set_tooltip_text(giop,
		_("Read song title and length only when starting to play"));
	gtk_box_append(GTK_BOX(gi_box), giop);
	giod = radio_new_with_label(options, "get_info_on_demand",
				    GTK_CHECK_BUTTON(giop),
				    _("When visible in the playlist"));
	gtk_widget_set_tooltip_text(giod,
		_("Read song title and length when the song is visible in the playlist"));
	gtk_box_append(GTK_BOX(gi_box), giod);
	giol = radio_new_with_label(options, "get_info_on_load",
				    GTK_CHECK_BUTTON(giop),
				    _("When added to the playlist"));
	gtk_widget_set_tooltip_text(giol,
		_("Read song title and length as soon as the song is loaded to the playlist"));
	gtk_box_append(GTK_BOX(gi_box), giol);
	gtk_box_append(GTK_BOX(info_box), gi_box);
	gtk_box_append(GTK_BOX(box), info_box);
	check_entry_row(options, "pause_between_songs",
			_("Pause between songs for"), box, _("seconds"), 3,
			&options->pause_entry);
	option_to_box(options, "smooth_title_scroll", _("Smooth title scroll"), box);
	option_to_box(options, "use_pl_metadata", _("Use meta-data in playlists"), box);

	box = section_new(page, _("Interface"));
	option_to_box(options, "show_numbers_in_pl", _("Show numbers in playlist"), box);
	opt = option_to_box(options, "always_show_cb",
			    _("Always show clutterbar"), box);
	gtk_widget_set_tooltip_text(opt,
		_("The \"clutterbar\" is the row of buttons at the left side of the main window"));
	option_to_box(options, "dim_titlebar", _("Dim titlebar when inactive"), box);
	option_to_box(options, "save_window_positions", _("Save window positions"), box);
	option_to_box(options, "show_wm_decorations",
		      _("Show window manager decorations"), box);
	opt = check_entry_row(options, "snap_windows", _("Snap windows at"),
			      box, _("pixels"), 3, &options->snap_entry);
	gtk_widget_set_tooltip_text(opt,
		_("When moving windows around, snap them together, and "
		  "towards screen edges at this distance"));
	row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	label = gtk_label_new(_("Mouse wheel adjusts volume by (%)"));
	gtk_box_append(GTK_BOX(row), label);
	mouse_change = 8;
	mouse_adj = gtk_adjustment_new(mouse_change, 1, 100, 1, 1, 1);
	options->mouse_spin = gtk_spin_button_new(GTK_ADJUSTMENT(mouse_adj),
						  1, 0);
	gtk_box_append(GTK_BOX(row), options->mouse_spin);
	gtk_box_append(GTK_BOX(box), row);
	option_to_box(options, "eq_doublesize_linked", _("Equalizer enlargement linked"), box);

	box = section_new(page, _("Playlist and file names"));
	option_to_box(options, "convert_%20", _("Convert %20 to space"), box);
	option_to_box(options, "convert_underscore", _("Convert underscore to space"), box);
	opt = option_to_box(options, "use_backslash_as_dir_delimiter",
			    _("Use '\\' as a directory delimiter"), box);
	gtk_widget_set_tooltip_text(opt,
		_("Recommended if you want to load playlists that were created in MS Windows"));

	box = section_new(page, _("Advanced"));
	option_to_box(options, "allow_multiple_instances", _("Allow multiple instances"), box);
	option_to_box(options, "sort_jump_to_file",
		      _("Sort \"Jump to file\" alphabetically"), box);
	opt = option_to_box(options, "use_realtime",
			    _("Use realtime priority when available"), box);
	gtk_widget_set_tooltip_text(opt,
		_("Run XMMS with higher priority (not recommended)"));
	g_signal_connect(opt, "toggled", G_CALLBACK(rt_toggled), options);

	return page_scroller(page);
}

static void playlist_font_browse(GtkWidget *button, gpointer data)
{
	PrefsOptions *options = data;

	(void) button;
	prefs_font_browse_dialog(_("Select playlist font:"),
				 GTK_ENTRY(options->playlist_font_entry));
}

static void mainwin_font_browse(GtkWidget *button, gpointer data)
{
	PrefsOptions *options = data;

	(void) button;
	prefs_font_browse_dialog(_("Select main window font:"),
				 GTK_ENTRY(options->mainwin_font_entry));
}

static void font_row(GtkWidget *box, const gchar *label_text,
		     GtkWidget *entry, GCallback callback,
		     PrefsOptions *options)
{
	GtkWidget *label = gtk_label_new(label_text);
	GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *browse = gtk_button_new_with_label(_("Browse"));
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_box_append(GTK_BOX(box), label);
	gtk_widget_set_hexpand(entry, TRUE);
	gtk_box_append(GTK_BOX(row), entry);
	g_signal_connect(browse, "clicked", callback, options);
	gtk_box_append(GTK_BOX(row), browse);
	gtk_box_append(GTK_BOX(box), row);
}

static GtkWidget *build_fonts_page(PrefsOptions *options)
{
	GtkWidget *page, *box;

	page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);

	box = section_new(page, _("Options"));
	option_to_box(options, "use_fontsets",
		      _("Use fontsets (Enable for multi-byte charset support)"),
		      box);

	box = section_new(page, _("Playlist"));
	options->playlist_font_entry = gtk_entry_new();
	font_row(box, _("Playlist font"), options->playlist_font_entry,
		 G_CALLBACK(playlist_font_browse), options);

	box = section_new(page, _("Main Window"));
	option_to_box(options, "mainwin_use_xfont", _("Use X font"), box);
	options->mainwin_font_entry = gtk_entry_new();
	font_row(box, _("Main window font"), options->mainwin_font_entry,
		 G_CALLBACK(mainwin_font_browse), options);

	return page_scroller(page);
}

static GtkWidget *build_title_page(PrefsOptions *options)
{
	GtkWidget *page, *box, *label;
	GtkWidget *desc, *moreinfo;

	page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);

	box = section_new(page, _("Title"));
	label = gtk_label_new(_("Title format:"));
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_box_append(GTK_BOX(box), label);
	options->title_entry = gtk_entry_new();
	gtk_widget_set_hexpand(options->title_entry, TRUE);
	gtk_box_append(GTK_BOX(box), options->title_entry);
	desc = xmms_titlestring_descriptions("pagfFetndyc", 2);
	gtk_widget_set_hexpand(desc, TRUE);
	gtk_box_append(GTK_BOX(box), desc);

	box = section_new(page, _("Advanced Title Options"));
	moreinfo = gtk_label_new(_(
	"%0.2n - Display a 0 padded 2 char long tracknumber\n"
	"\n"
	"For more details, please read the included README or "
	"http://www.xmms.org/docs/readme.php"));
	gtk_label_set_justify(GTK_LABEL(moreinfo), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(moreinfo), 0.0);
	gtk_label_set_wrap(GTK_LABEL(moreinfo), TRUE);
	gtk_box_append(GTK_BOX(box), moreinfo);

	return page_scroller(page);
}

PrefsOptions *prefs_options_new(PrefsClient *client)
{
	PrefsOptions *options = g_new0(PrefsOptions, 1);

	options->client = client;
	options->options_page = build_options_page(options);
	options->fonts_page = build_fonts_page(options);
	options->title_page = build_title_page(options);
	return options;
}
GtkWidget *prefs_options_options_page(PrefsOptions *options)
{
	return options->options_page;
}
GtkWidget *prefs_options_fonts_page(PrefsOptions *options)
{
	return options->fonts_page;
}
GtkWidget *prefs_options_title_page(PrefsOptions *options)
{
	return options->title_page;
}
