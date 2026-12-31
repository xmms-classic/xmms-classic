#include "configure.h"
#include "config.h"

#include <string.h>
#include <gtk/gtk.h>
#include "libxmms/dirbrowser.h"
#include "libxmms/titlestring.h"
#include "libxmms/util.h"
#include "xmms/i18n.h"

static GtkWidget *configurewin;
static GtkWidget *proxy_fields, *proxy_auth_use, *proxy_auth_fields;
static GtkWidget *save_fields, *title_box, *title_desc, *rg_mode_frame;
static GtkWidget *buffer_spin, *prebuffer_spin, *stream_title;
static GtkWidget *proxy_use, *proxy_host;
static GtkWidget *proxy_port, *proxy_user, *proxy_pass, *save_use, *save_path;
static GtkWidget *title_override, *title_format, *disable_id3v2;
static GtkWidget *rg_use, *rg_track, *rg_album;
static GtkWidget *rg_clip, *rg_boost, *save_dirbrowser;

static const gchar *text_or_empty(const gchar *text)
{
	return text ? text : "";
}

static GtkWidget *named_check(const gchar *label, const gchar *name,
			      gboolean active)
{
	GtkWidget *widget = gtk_check_button_new_with_label(label);

	gtk_widget_set_name(widget, name);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(widget), active);
	return widget;
}

static GtkWidget *named_entry(const gchar *text, const gchar *name)
{
	GtkWidget *entry = gtk_entry_new();

	gtk_widget_set_name(entry, name);
	gtk_editable_set_text(GTK_EDITABLE(entry), text_or_empty(text));
	return entry;
}

static GtkWidget *named_label(const gchar *text)
{
	GtkWidget *label = gtk_label_new(text);

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	return label;
}

static GtkWidget *frame_box(GtkWidget *frame, GtkOrientation orientation,
			    gint spacing, gint margin)
{
	GtkWidget *box = gtk_box_new(orientation, spacing);

	gtk_widget_set_margin_start(box, margin);
	gtk_widget_set_margin_end(box, margin);
	gtk_widget_set_margin_top(box, margin);
	gtk_widget_set_margin_bottom(box, margin);
	gtk_frame_set_child(GTK_FRAME(frame), box);
	return box;
}

static void set_string(gchar **target, const gchar *value, gboolean empty_null)
{
	g_free(*target);
	*target = value && (!empty_null || *value) ? g_strdup(value) : NULL;
}

static void update_proxy_sensitivity(void)
{
	gboolean use = gtk_check_button_get_active(GTK_CHECK_BUTTON(proxy_use));
	gboolean auth = use &&
		gtk_check_button_get_active(GTK_CHECK_BUTTON(proxy_auth_use));

	gtk_widget_set_sensitive(proxy_fields, use);
	gtk_widget_set_sensitive(proxy_auth_use, use);
	gtk_widget_set_sensitive(proxy_auth_fields, auth);
}

static void proxy_toggled(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	update_proxy_sensitivity();
}

static void save_toggled(GtkWidget *widget, gpointer data)
{
	(void) data;
	gtk_widget_set_sensitive(
		save_fields,
		gtk_check_button_get_active(GTK_CHECK_BUTTON(widget)));
}

static void title_toggled(GtkWidget *widget, gpointer data)
{
	gboolean override = gtk_check_button_get_active(GTK_CHECK_BUTTON(widget));

	(void) data;
	gtk_widget_set_sensitive(title_box, override);
	gtk_widget_set_sensitive(title_desc, override);
}

static void replaygain_toggled(GtkWidget *widget, gpointer data)
{
	(void) data;
	gtk_widget_set_sensitive(
		rg_mode_frame,
		gtk_check_button_get_active(GTK_CHECK_BUTTON(widget)));
}

static void dirbrowser_destroyed(GtkWidget *widget, gpointer data)
{
	(void) widget;
	*(GtkWidget **) data = NULL;
}

static void save_dir_selected(gchar *dir)
{
	gtk_editable_set_text(GTK_EDITABLE(save_path), dir);
}

static void save_browse_clicked(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	if (save_dirbrowser)
		return;
	save_dirbrowser = xmms_create_dir_browser(
		_("Select the directory where you want to store the FFmpeg Audio Player streams:"),
		(gchar *) gtk_editable_get_text(GTK_EDITABLE(save_path)),
		GTK_SELECTION_SINGLE, save_dir_selected);
	g_signal_connect(save_dirbrowser, "destroy",
			 G_CALLBACK(dirbrowser_destroyed), &save_dirbrowser);
	gtk_window_set_transient_for(GTK_WINDOW(save_dirbrowser),
				     GTK_WINDOW(configurewin));
	gtk_widget_show(save_dirbrowser);
}

static void configurewin_destroyed(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	if (save_dirbrowser)
		gtk_window_destroy(GTK_WINDOW(save_dirbrowser));
	save_dirbrowser = NULL;
	configurewin = NULL;
}

static void configurewin_ok(GtkWidget *widget, gpointer data)
{
	FfAudioConfig config;
	(void) widget;
	(void) data;

	ff_audio_config_init(&config);
	config.use_replaygain = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(rg_use));
	config.replaygain_mode = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(rg_track)) ?
		FFAUDIO_REPLAYGAIN_TRACK : FFAUDIO_REPLAYGAIN_ALBUM;
	config.use_anticlip = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(rg_clip));
	config.use_booster = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(rg_boost));
	config.http_buffer_size = gtk_spin_button_get_value_as_int(
		GTK_SPIN_BUTTON(buffer_spin));
	config.http_prebuffer = gtk_spin_button_get_value_as_int(
		GTK_SPIN_BUTTON(prebuffer_spin));
	config.cast_title_streaming = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(stream_title));
	config.use_proxy = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(proxy_use));
	set_string(&config.proxy_host,
		   gtk_editable_get_text(GTK_EDITABLE(proxy_host)), FALSE);
	config.proxy_port = ff_audio_config_parse_port(
		gtk_editable_get_text(GTK_EDITABLE(proxy_port)));
	config.proxy_use_auth = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(proxy_auth_use));
	set_string(&config.proxy_user,
		   gtk_editable_get_text(GTK_EDITABLE(proxy_user)), TRUE);
	set_string(&config.proxy_pass,
		   gtk_editable_get_text(GTK_EDITABLE(proxy_pass)), TRUE);
	config.save_http_stream = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(save_use));
	set_string(&config.save_http_path,
		   gtk_editable_get_text(GTK_EDITABLE(save_path)), FALSE);
	config.tag_override = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(title_override));
	config.disable_id3v2 = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(disable_id3v2));
	set_string(&config.tag_format,
		   gtk_editable_get_text(GTK_EDITABLE(title_format)), FALSE);
	ff_audio_config_save(&config);
	ff_audio_config_clear(&config);
	gtk_window_destroy(GTK_WINDOW(configurewin));
}

static GtkWidget *streaming_page(const FfAudioConfig *config)
{
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget *frame, *box, *row, *label, *button;
	GtkAdjustment *adj;

	frame = gtk_frame_new(_("Buffering:"));
	xmms_box_pack_start(GTK_BOX(page), frame, FALSE, 0);
	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(box), TRUE);
	gtk_widget_set_margin_start(box, 10);
	gtk_widget_set_margin_end(box, 10);
	gtk_widget_set_margin_top(box, 10);
	gtk_widget_set_margin_bottom(box, 10);
	gtk_frame_set_child(GTK_FRAME(frame), box);

	row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	xmms_box_pack_start(GTK_BOX(box), row, TRUE, 0);
	label = gtk_label_new(_("Buffer size (kb):"));
	xmms_box_pack_start(GTK_BOX(row), label, FALSE, 0);
	adj = gtk_adjustment_new(config->http_buffer_size, 4, 4096, 4, 4, 4);
	buffer_spin = gtk_spin_button_new(adj, 8, 0);
	gtk_widget_set_name(buffer_spin, "ffaudio-http-buffer-size");
	gtk_widget_set_size_request(buffer_spin, 60, -1);
	xmms_box_pack_start(GTK_BOX(row), buffer_spin, FALSE, 0);

	row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	xmms_box_pack_start(GTK_BOX(box), row, TRUE, 0);
	label = gtk_label_new(_("Pre-buffer (percent):"));
	xmms_box_pack_start(GTK_BOX(row), label, FALSE, 0);
	adj = gtk_adjustment_new(config->http_prebuffer, 0, 90, 1, 1, 1);
	prebuffer_spin = gtk_spin_button_new(adj, 1, 0);
	gtk_widget_set_name(prebuffer_spin, "ffaudio-http-prebuffer");
	gtk_widget_set_size_request(prebuffer_spin, 60, -1);
	xmms_box_pack_start(GTK_BOX(row), prebuffer_spin, FALSE, 0);

	stream_title = named_check(_("Enable SHOUT/Icecast title streaming"),
				   "ffaudio-cast-title-streaming",
				   config->cast_title_streaming);
	xmms_box_pack_start(GTK_BOX(page), stream_title, FALSE, 0);

	frame = gtk_frame_new(_("Proxy:"));
	xmms_box_pack_start(GTK_BOX(page), frame, FALSE, 0);
	box = frame_box(frame, GTK_ORIENTATION_VERTICAL, 5, 10);

	proxy_use = named_check(_("Use proxy"), "ffaudio-use-proxy",
				config->use_proxy);
	g_signal_connect(proxy_use, "toggled", G_CALLBACK(proxy_toggled), NULL);
	xmms_box_pack_start(GTK_BOX(box), proxy_use, FALSE, 0);

	proxy_fields = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_name(proxy_fields, "ffaudio-proxy-fields");
	xmms_box_pack_start(GTK_BOX(box), proxy_fields, FALSE, 0);
	label = gtk_label_new(_("Host:"));
	xmms_box_pack_start(GTK_BOX(proxy_fields), label, FALSE, 0);
	proxy_host = named_entry(config->proxy_host, "ffaudio-proxy-host");
	xmms_box_pack_start(GTK_BOX(proxy_fields), proxy_host, TRUE, 0);
	label = gtk_label_new(_("Port:"));
	xmms_box_pack_start(GTK_BOX(proxy_fields), label, FALSE, 0);
	g_autofree gchar *port_text = g_strdup_printf("%d", config->proxy_port);
	proxy_port = named_entry(port_text, "ffaudio-proxy-port");
	gtk_widget_set_size_request(proxy_port, 50, -1);
	xmms_box_pack_start(GTK_BOX(proxy_fields), proxy_port, FALSE, 0);

	proxy_auth_use = named_check(_("Use authentication"),
				     "ffaudio-proxy-use-auth",
				     config->proxy_use_auth);
	g_signal_connect(proxy_auth_use, "toggled", G_CALLBACK(proxy_toggled),
			 NULL);
	xmms_box_pack_start(GTK_BOX(box), proxy_auth_use, FALSE, 0);

	proxy_auth_fields = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_name(proxy_auth_fields, "ffaudio-proxy-auth-fields");
	xmms_box_pack_start(GTK_BOX(box), proxy_auth_fields, FALSE, 0);
	label = gtk_label_new(_("Username:"));
	xmms_box_pack_start(GTK_BOX(proxy_auth_fields), label, FALSE, 0);
	proxy_user = named_entry(config->proxy_user, "ffaudio-proxy-user");
	xmms_box_pack_start(GTK_BOX(proxy_auth_fields), proxy_user, TRUE, 0);
	label = gtk_label_new(_("Password:"));
	xmms_box_pack_start(GTK_BOX(proxy_auth_fields), label, FALSE, 0);
	proxy_pass = named_entry(config->proxy_pass, "ffaudio-proxy-pass");
	gtk_entry_set_visibility(GTK_ENTRY(proxy_pass), FALSE);
	xmms_box_pack_start(GTK_BOX(proxy_auth_fields), proxy_pass, TRUE, 0);

	frame = gtk_frame_new(_("Save stream to disk:"));
	xmms_box_pack_start(GTK_BOX(page), frame, FALSE, 0);
	box = frame_box(frame, GTK_ORIENTATION_VERTICAL, 5, 10);

	save_use = named_check(_("Save stream to disk"),
			       "ffaudio-save-http-stream",
			       config->save_http_stream);
	g_signal_connect(save_use, "toggled", G_CALLBACK(save_toggled), NULL);
	xmms_box_pack_start(GTK_BOX(box), save_use, FALSE, 0);

	save_fields = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_name(save_fields, "ffaudio-save-http-fields");
	xmms_box_pack_start(GTK_BOX(box), save_fields, FALSE, 0);
	label = gtk_label_new(_("Path:"));
	xmms_box_pack_start(GTK_BOX(save_fields), label, FALSE, 0);
	save_path = named_entry(config->save_http_path, "ffaudio-save-http-path");
	xmms_box_pack_start(GTK_BOX(save_fields), save_path, TRUE, 0);
	button = gtk_button_new_with_label(_("Browse"));
	gtk_widget_set_name(button, "ffaudio-save-http-browse");
	g_signal_connect(button, "clicked", G_CALLBACK(save_browse_clicked),
			 NULL);
	xmms_box_pack_start(GTK_BOX(save_fields), button, FALSE, 0);

	update_proxy_sensitivity();
	gtk_widget_set_sensitive(
		save_fields,
		gtk_check_button_get_active(GTK_CHECK_BUTTON(save_use)));
	return page;
}

static GtkWidget *title_page(const FfAudioConfig *config)
{
	GtkWidget *page = gtk_frame_new(_("Tags:"));
	GtkWidget *box = frame_box(page, GTK_ORIENTATION_VERTICAL, 10, 10);
	GtkWidget *label;

	title_override = named_check(_("Override generic titles"),
				     "ffaudio-tag-override",
				     config->tag_override);
	g_signal_connect(title_override, "toggled", G_CALLBACK(title_toggled),
			 NULL);
	xmms_box_pack_start(GTK_BOX(box), title_override, FALSE, 0);

	title_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_name(title_box, "ffaudio-tag-format-box");
	xmms_box_pack_start(GTK_BOX(box), title_box, FALSE, 0);
	label = gtk_label_new(_("Title format:"));
	xmms_box_pack_start(GTK_BOX(title_box), label, FALSE, 0);
	title_format = named_entry(config->tag_format, "ffaudio-tag-format");
	xmms_box_pack_start(GTK_BOX(title_box), title_format, TRUE, 0);

	title_desc = xmms_titlestring_descriptions("pafFetndgc", 2);
	xmms_box_pack_start(GTK_BOX(box), title_desc, FALSE, 0);
	gtk_widget_set_sensitive(title_box, config->tag_override);
	gtk_widget_set_sensitive(title_desc, config->tag_override);
	disable_id3v2 = named_check(_("Disable ID3v2 tags"),
				    "ffaudio-disable-id3v2",
				    config->disable_id3v2);
	xmms_box_pack_start(GTK_BOX(box), disable_id3v2, FALSE, 0);
	return page;
}

static GtkWidget *replaygain_page(const FfAudioConfig *config)
{
	GtkWidget *page = gtk_frame_new(_("ReplayGain Settings:"));
	GtkWidget *box = frame_box(page, GTK_ORIENTATION_VERTICAL, 10, 10);
	GtkWidget *type_box;

	rg_clip = named_check(_("Enable Clipping Prevention"),
			      "ffaudio-use-anticlip",
			      config->use_anticlip);
	xmms_box_pack_start(GTK_BOX(box), rg_clip, FALSE, 0);
	rg_use = named_check(_("Enable ReplayGain"), "ffaudio-use-replaygain",
			     config->use_replaygain);
	xmms_box_pack_start(GTK_BOX(box), rg_use, FALSE, 0);

	rg_mode_frame = gtk_frame_new(_("ReplayGain Type:"));
	gtk_widget_set_name(rg_mode_frame, "ffaudio-replaygain-mode");
	xmms_box_pack_start(GTK_BOX(box), rg_mode_frame, FALSE, 0);
	type_box = frame_box(rg_mode_frame, GTK_ORIENTATION_VERTICAL, 5, 5);

	rg_track = named_check(_("use Track Gain/Peak"),
			       "ffaudio-replaygain-track",
			       config->replaygain_mode ==
			       FFAUDIO_REPLAYGAIN_TRACK);
	xmms_box_pack_start(GTK_BOX(type_box), rg_track, FALSE, 0);
	rg_album = named_check(_("use Album Gain/Peak"),
			       "ffaudio-replaygain-album",
			       config->replaygain_mode ==
			       FFAUDIO_REPLAYGAIN_ALBUM);
	gtk_check_button_set_group(GTK_CHECK_BUTTON(rg_album),
				   GTK_CHECK_BUTTON(rg_track));
	xmms_box_pack_start(GTK_BOX(type_box), rg_album, FALSE, 0);

	rg_boost = named_check(_("Enable 6dB Boost + Hard Limiting"),
			       "ffaudio-use-booster", config->use_booster);
	xmms_box_pack_start(GTK_BOX(box), rg_boost, FALSE, 0);

	g_signal_connect(rg_use, "toggled", G_CALLBACK(replaygain_toggled),
			 NULL);
	gtk_widget_set_sensitive(rg_mode_frame, config->use_replaygain);
	return page;
}

void ffaudio_configure(void)
{
	FfAudioConfig config;
	GtkWidget *box, *notebook, *buttons, *ok, *cancel;

	if (configurewin)
	{
		gtk_window_present(GTK_WINDOW(configurewin));
		return;
	}
	ff_audio_config_load(&config);
	configurewin = gtk_window_new();
	gtk_widget_set_name(configurewin, "ffaudio-configure");
	g_signal_connect(configurewin, "destroy",
			 G_CALLBACK(configurewin_destroyed), NULL);
	gtk_window_set_title(GTK_WINDOW(configurewin),
			     _("FFmpeg Audio Player Configuration"));
	gtk_window_set_resizable(GTK_WINDOW(configurewin), FALSE);

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(box, 10);
	gtk_widget_set_margin_end(box, 10);
	gtk_widget_set_margin_top(box, 10);
	gtk_widget_set_margin_bottom(box, 10);
	gtk_window_set_child(GTK_WINDOW(configurewin), box);

	notebook = gtk_notebook_new();
	xmms_box_pack_start(GTK_BOX(box), notebook, TRUE, 0);
	gtk_notebook_append_page(GTK_NOTEBOOK(notebook),
				 streaming_page(&config),
				 gtk_label_new(_("Streaming")));
	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), title_page(&config),
				 gtk_label_new(_("Title")));
	gtk_notebook_append_page(GTK_NOTEBOOK(notebook),
				 replaygain_page(&config),
				 gtk_label_new(_("ReplayGain")));

	buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(buttons), TRUE);
	gtk_widget_set_halign(buttons, GTK_ALIGN_END);
	xmms_box_pack_start(GTK_BOX(box), buttons, FALSE, 0);
	ok = gtk_button_new_with_label(_("OK"));
	gtk_widget_set_name(ok, "ffaudio-ok");
	g_signal_connect(ok, "clicked", G_CALLBACK(configurewin_ok), NULL);
	xmms_box_pack_start(GTK_BOX(buttons), ok, TRUE, 0);
	cancel = gtk_button_new_with_label(_("Cancel"));
	gtk_widget_set_name(cancel, "ffaudio-cancel");
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), configurewin);
	xmms_box_pack_start(GTK_BOX(buttons), cancel, TRUE, 0);
	gtk_window_set_default_widget(GTK_WINDOW(configurewin), ok);
	ff_audio_config_clear(&config);
	gtk_window_present(GTK_WINDOW(configurewin));
}
