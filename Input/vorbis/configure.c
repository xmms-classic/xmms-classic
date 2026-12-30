#include "config.h"

#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <pthread.h>

#include "vorbis.h"
#include "libxmms/configfile.h"
#include "libxmms/dirbrowser.h"
#include "libxmms/titlestring.h"
#include "xmms/i18n.h"
#include "libxmms/util.h"
#include "xmms/plugin.h"

extern pthread_mutex_t vf_mutex;

static GtkWidget *vorbis_configurewin = NULL;
static GtkWidget *vbox, *notebook;

static GtkWidget *streaming_proxy_use, *streaming_proxy_host_entry;
static GtkWidget *streaming_proxy_port_entry, *streaming_save_entry;
static GtkWidget *streaming_save_use, *streaming_size_spin, *streaming_pre_spin;
static GtkWidget *streaming_proxy_auth_use;
static GtkWidget *streaming_proxy_auth_pass_entry, *streaming_proxy_auth_user_entry;
static GtkWidget *streaming_proxy_auth_user_label, *streaming_proxy_auth_pass_label;
static GtkWidget *streaming_proxy_hbox, *streaming_proxy_auth_hbox;
static GtkWidget *streaming_save_dirbrowser, *streaming_save_hbox;
static GtkWidget *title_tag_override, *title_tag_box, *title_tag_entry, *title_desc;
static GtkWidget *rg_switch, *rg_clip_switch, *rg_booster_switch, *rg_track_gain;

vorbis_config_t vorbis_cfg;

static void vorbis_widget_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void vorbis_configurewin_ok(GtkWidget * widget, gpointer data)
{
	GtkCheckButton *tb;

	vorbis_cfg.http_buffer_size =
		gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(streaming_size_spin));
	vorbis_cfg.http_prebuffer =
		gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(streaming_pre_spin));

	vorbis_cfg.use_proxy = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_proxy_use));
	g_free(vorbis_cfg.proxy_host);
	vorbis_cfg.proxy_host = g_strdup(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_host_entry)));
	vorbis_cfg.proxy_port = atoi(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_port_entry)));

	vorbis_cfg.proxy_use_auth = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_proxy_auth_use));

	g_free(vorbis_cfg.proxy_user);
	vorbis_cfg.proxy_user = NULL;
	if(strlen(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_auth_user_entry))) > 0)
		vorbis_cfg.proxy_user = g_strdup(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_auth_user_entry)));

	g_free(vorbis_cfg.proxy_pass);
	vorbis_cfg.proxy_pass = NULL;
	if(strlen(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_auth_pass_entry))) > 0)
		vorbis_cfg.proxy_pass = g_strdup(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_auth_pass_entry)));


	vorbis_cfg.save_http_stream = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_save_use));
	g_free(vorbis_cfg.save_http_path);
	vorbis_cfg.save_http_path = g_strdup(gtk_editable_get_text(GTK_EDITABLE(streaming_save_entry)));
	g_free(vorbis_cfg.tag_format);
        vorbis_cfg.tag_format = g_strdup(gtk_editable_get_text(GTK_EDITABLE(title_tag_entry)));

	tb = GTK_CHECK_BUTTON(title_tag_override);
	vorbis_cfg.tag_override = gtk_check_button_get_active(tb);
	tb = GTK_CHECK_BUTTON(rg_switch);
	vorbis_cfg.use_replaygain = gtk_check_button_get_active(tb);
	tb = GTK_CHECK_BUTTON(rg_clip_switch);
	vorbis_cfg.use_anticlip = gtk_check_button_get_active(tb);
	tb = GTK_CHECK_BUTTON(rg_booster_switch);
	vorbis_cfg.use_booster = gtk_check_button_get_active(tb);
	tb = GTK_CHECK_BUTTON(rg_track_gain);
	if (gtk_check_button_get_active(tb))
		vorbis_cfg.replaygain_mode = REPLAYGAIN_MODE_TRACK;
	else
		vorbis_cfg.replaygain_mode = REPLAYGAIN_MODE_ALBUM;


	vorbis_config_save(&vorbis_cfg);
	gtk_window_destroy(GTK_WINDOW(vorbis_configurewin));
}

static void proxy_use_cb(GtkWidget * w, gpointer data)
{
	gboolean use_proxy, use_proxy_auth;

	use_proxy = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_proxy_use));
	use_proxy_auth = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_proxy_auth_use));

	gtk_widget_set_sensitive(streaming_proxy_hbox, use_proxy);
	gtk_widget_set_sensitive(streaming_proxy_auth_use, use_proxy);
	gtk_widget_set_sensitive(streaming_proxy_auth_hbox, use_proxy && use_proxy_auth);
}

static void proxy_auth_use_cb(GtkWidget *w, gpointer data)
{
	gboolean use_proxy, use_proxy_auth;

	use_proxy = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_proxy_use));
	use_proxy_auth = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_proxy_auth_use));

	gtk_widget_set_sensitive(streaming_proxy_auth_hbox, use_proxy && use_proxy_auth);
}

static void streaming_save_dirbrowser_cb(gchar * dir)
{
	gtk_editable_set_text(GTK_EDITABLE(streaming_save_entry), dir);
}

static void streaming_save_browse_cb(GtkWidget * w, gpointer data)
{
	if (streaming_save_dirbrowser)
		return;

	streaming_save_dirbrowser =
		xmms_create_dir_browser(_("Select the directory where you want "
					  "to store the Ogg Vorbis streams:"),
					vorbis_cfg.save_http_path,
					GTK_SELECTION_SINGLE,
					streaming_save_dirbrowser_cb);
	g_signal_connect(streaming_save_dirbrowser, "destroy",
			   G_CALLBACK(vorbis_widget_destroyed),
			   &streaming_save_dirbrowser);
	gtk_window_set_transient_for(GTK_WINDOW(streaming_save_dirbrowser),
				     GTK_WINDOW(vorbis_configurewin));
	gtk_widget_show(streaming_save_dirbrowser);
}

static void streaming_save_use_cb(GtkWidget * w, gpointer data)
{
	gboolean save_stream;

	save_stream = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_save_use));

	gtk_widget_set_sensitive(streaming_save_hbox, save_stream);
}

static void configure_destroy(GtkWidget * w, gpointer data)
{
}

static void title_tag_override_cb(GtkWidget * w, gpointer data)
{
	gboolean override;
	override = gtk_check_button_get_active(GTK_CHECK_BUTTON(title_tag_override));
	gtk_widget_set_sensitive(title_tag_box, override);
	gtk_widget_set_sensitive(title_desc, override);
}

static void rg_switch_cb(GtkWidget * w, gpointer data)
{
	gtk_widget_set_sensitive(GTK_WIDGET(data), gtk_check_button_get_active(GTK_CHECK_BUTTON(w)));
}

void vorbis_configure(void)
{
	GtkWidget *streaming_vbox;
	GtkWidget *streaming_buf_frame, *streaming_buf_hbox;
	GtkWidget *streaming_size_box, *streaming_size_label;
	GtkWidget *streaming_pre_box, *streaming_pre_label;
	GtkWidget *streaming_proxy_frame, *streaming_proxy_vbox;
	GtkWidget *streaming_proxy_port_label, 	*streaming_proxy_host_label;
	GtkWidget *streaming_save_frame, *streaming_save_vbox;
	GtkWidget *streaming_save_label, *streaming_save_browse;
	GtkWidget *title_frame, *title_tag_vbox, *title_tag_label;
	GtkWidget *rg_frame, *rg_vbox;
	GtkWidget *bbox, *ok, *cancel;
	GtkWidget *rg_type_frame, *rg_type_vbox, *rg_album_gain;
	GtkAdjustment *streaming_size_adj, *streaming_pre_adj;

	char *temp;

	if (vorbis_configurewin != NULL)
	{
		gtk_window_present(GTK_WINDOW(vorbis_configurewin));
		return;
	}

	vorbis_configurewin = gtk_window_new();
	g_signal_connect(vorbis_configurewin, "destroy",
			 G_CALLBACK(vorbis_widget_destroyed),
			 &vorbis_configurewin);
	g_signal_connect(vorbis_configurewin, "destroy",
			 G_CALLBACK(configure_destroy), &vorbis_configurewin);
	gtk_window_set_title(GTK_WINDOW(vorbis_configurewin), _("Ogg Vorbis Configuration"));
	gtk_window_set_resizable(GTK_WINDOW(vorbis_configurewin), FALSE);
	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(vorbis_configurewin), vbox);

	notebook = gtk_notebook_new();
	xmms_box_pack_start(GTK_BOX(vbox), notebook, TRUE, 0);

	streaming_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	streaming_buf_frame = gtk_frame_new(_("Buffering:"));
	xmms_box_pack_start(GTK_BOX(streaming_vbox), streaming_buf_frame, FALSE, 0);

	streaming_buf_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(streaming_buf_hbox), TRUE);
	gtk_widget_set_margin_start(streaming_buf_hbox, 10);
	gtk_widget_set_margin_end(streaming_buf_hbox, 10);
	gtk_widget_set_margin_top(streaming_buf_hbox, 10);
	gtk_widget_set_margin_bottom(streaming_buf_hbox, 10);
	gtk_frame_set_child(GTK_FRAME(streaming_buf_frame), streaming_buf_hbox);

	streaming_size_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	xmms_box_pack_start(GTK_BOX(streaming_buf_hbox), streaming_size_box, TRUE, 0);
	streaming_size_label = gtk_label_new(_("Buffer size (kb):"));
	xmms_box_pack_start(GTK_BOX(streaming_size_box), streaming_size_label, FALSE, 0);
	streaming_size_adj = gtk_adjustment_new(vorbis_cfg.http_buffer_size, 4, 4096, 4, 4, 4);
	streaming_size_spin = gtk_spin_button_new(GTK_ADJUSTMENT(streaming_size_adj), 8, 0);
	gtk_widget_set_size_request(streaming_size_spin, 60, -1);
	xmms_box_pack_start(GTK_BOX(streaming_size_box), streaming_size_spin, FALSE, 0);

	streaming_pre_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	xmms_box_pack_start(GTK_BOX(streaming_buf_hbox), streaming_pre_box, TRUE, 0);
	streaming_pre_label = gtk_label_new(_("Pre-buffer (percent):"));
	xmms_box_pack_start(GTK_BOX(streaming_pre_box), streaming_pre_label, FALSE, 0);
	streaming_pre_adj = gtk_adjustment_new(vorbis_cfg.http_prebuffer, 0, 90, 1, 1, 1);
	streaming_pre_spin = gtk_spin_button_new(GTK_ADJUSTMENT(streaming_pre_adj), 1, 0);
	gtk_widget_set_size_request(streaming_pre_spin, 60, -1);
	xmms_box_pack_start(GTK_BOX(streaming_pre_box), streaming_pre_spin, FALSE, 0);

	streaming_proxy_frame = gtk_frame_new(_("Proxy:"));
	xmms_box_pack_start(GTK_BOX(streaming_vbox), streaming_proxy_frame, FALSE, 0);

	streaming_proxy_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(streaming_proxy_vbox, 10);
	gtk_widget_set_margin_end(streaming_proxy_vbox, 10);
	gtk_widget_set_margin_top(streaming_proxy_vbox, 10);
	gtk_widget_set_margin_bottom(streaming_proxy_vbox, 10);
	gtk_frame_set_child(GTK_FRAME(streaming_proxy_frame), streaming_proxy_vbox);

	streaming_proxy_use = gtk_check_button_new_with_label(_("Use proxy"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(streaming_proxy_use), vorbis_cfg.use_proxy);
	g_signal_connect(streaming_proxy_use, "toggled", G_CALLBACK(proxy_use_cb), NULL);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_vbox), streaming_proxy_use, FALSE, 0);

	streaming_proxy_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_sensitive(streaming_proxy_hbox, vorbis_cfg.use_proxy);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_vbox), streaming_proxy_hbox, FALSE, 0);

	streaming_proxy_host_label = gtk_label_new(_("Host:"));
	xmms_box_pack_start(GTK_BOX(streaming_proxy_hbox), streaming_proxy_host_label, FALSE, 0);

	streaming_proxy_host_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(streaming_proxy_host_entry), vorbis_cfg.proxy_host);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_hbox), streaming_proxy_host_entry, TRUE, 0);

	streaming_proxy_port_label = gtk_label_new(_("Port:"));
	xmms_box_pack_start(GTK_BOX(streaming_proxy_hbox), streaming_proxy_port_label, FALSE, 0);

	streaming_proxy_port_entry = gtk_entry_new();
	gtk_widget_set_size_request(streaming_proxy_port_entry, 50, -1);
	temp = g_strdup_printf("%d", vorbis_cfg.proxy_port);
	gtk_editable_set_text(GTK_EDITABLE(streaming_proxy_port_entry), temp);
	g_free(temp);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_hbox), streaming_proxy_port_entry, FALSE, 0);

	streaming_proxy_auth_use = gtk_check_button_new_with_label(_("Use authentication"));
	gtk_widget_set_sensitive(streaming_proxy_auth_use, vorbis_cfg.use_proxy);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(streaming_proxy_auth_use), vorbis_cfg.proxy_use_auth);
	g_signal_connect(streaming_proxy_auth_use, "toggled", G_CALLBACK(proxy_auth_use_cb), NULL);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_vbox), streaming_proxy_auth_use, FALSE, 0);

	streaming_proxy_auth_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_sensitive(streaming_proxy_auth_hbox, vorbis_cfg.use_proxy && vorbis_cfg.proxy_use_auth);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_vbox), streaming_proxy_auth_hbox, FALSE, 0);

	streaming_proxy_auth_user_label = gtk_label_new(_("Username:"));
	xmms_box_pack_start(GTK_BOX(streaming_proxy_auth_hbox), streaming_proxy_auth_user_label, FALSE, 0);

	streaming_proxy_auth_user_entry = gtk_entry_new();
	if(vorbis_cfg.proxy_user)
		gtk_editable_set_text(GTK_EDITABLE(streaming_proxy_auth_user_entry), vorbis_cfg.proxy_user);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_auth_hbox), streaming_proxy_auth_user_entry, TRUE, 0);

	streaming_proxy_auth_pass_label = gtk_label_new(_("Password:"));
	xmms_box_pack_start(GTK_BOX(streaming_proxy_auth_hbox), streaming_proxy_auth_pass_label, FALSE, 0);

	streaming_proxy_auth_pass_entry = gtk_entry_new();
	if(vorbis_cfg.proxy_pass)
		gtk_editable_set_text(GTK_EDITABLE(streaming_proxy_auth_pass_entry), vorbis_cfg.proxy_pass);
	gtk_entry_set_visibility(GTK_ENTRY(streaming_proxy_auth_pass_entry), FALSE);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_auth_hbox), streaming_proxy_auth_pass_entry, TRUE, 0);


	streaming_save_frame = gtk_frame_new(_("Save stream to disk:"));
	xmms_box_pack_start(GTK_BOX(streaming_vbox), streaming_save_frame, FALSE, 0);

	streaming_save_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(streaming_save_vbox, 10);
	gtk_widget_set_margin_end(streaming_save_vbox, 10);
	gtk_widget_set_margin_top(streaming_save_vbox, 10);
	gtk_widget_set_margin_bottom(streaming_save_vbox, 10);
	gtk_frame_set_child(GTK_FRAME(streaming_save_frame), streaming_save_vbox);

	streaming_save_use = gtk_check_button_new_with_label(_("Save stream to disk"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(streaming_save_use), vorbis_cfg.save_http_stream);
	g_signal_connect(streaming_save_use, "toggled", G_CALLBACK(streaming_save_use_cb), NULL);
	xmms_box_pack_start(GTK_BOX(streaming_save_vbox), streaming_save_use, FALSE, 0);

	streaming_save_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_sensitive(streaming_save_hbox, vorbis_cfg.save_http_stream);
	xmms_box_pack_start(GTK_BOX(streaming_save_vbox), streaming_save_hbox, FALSE, 0);

	streaming_save_label = gtk_label_new(_("Path:"));
	xmms_box_pack_start(GTK_BOX(streaming_save_hbox), streaming_save_label, FALSE, 0);

	streaming_save_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(streaming_save_entry), vorbis_cfg.save_http_path);
	xmms_box_pack_start(GTK_BOX(streaming_save_hbox), streaming_save_entry, TRUE, 0);

	streaming_save_browse = gtk_button_new_with_label(_("Browse"));
	g_signal_connect(streaming_save_browse, "clicked", G_CALLBACK(streaming_save_browse_cb), NULL);
	xmms_box_pack_start(GTK_BOX(streaming_save_hbox), streaming_save_browse, FALSE, 0);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), streaming_vbox, gtk_label_new(_("Streaming")));


	title_frame = gtk_frame_new(_("Ogg Vorbis Tags:"));

	title_tag_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(title_tag_vbox, 10);
	gtk_widget_set_margin_end(title_tag_vbox, 10);
	gtk_widget_set_margin_top(title_tag_vbox, 10);
	gtk_widget_set_margin_bottom(title_tag_vbox, 10);
	gtk_frame_set_child(GTK_FRAME(title_frame), title_tag_vbox);

	title_tag_override = gtk_check_button_new_with_label(_("Override generic titles"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(title_tag_override), vorbis_cfg.tag_override);
	g_signal_connect(title_tag_override, "toggled",
			 G_CALLBACK(title_tag_override_cb), NULL);
	xmms_box_pack_start(GTK_BOX(title_tag_vbox), title_tag_override, FALSE, 0);

        title_tag_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_sensitive(title_tag_box, vorbis_cfg.tag_override);
	xmms_box_pack_start(GTK_BOX(title_tag_vbox), title_tag_box, FALSE, 0);

	title_tag_label = gtk_label_new(_("Title format:"));
	xmms_box_pack_start(GTK_BOX(title_tag_box), title_tag_label, FALSE, 0);

	title_tag_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(title_tag_entry), vorbis_cfg.tag_format);
	xmms_box_pack_start(GTK_BOX(title_tag_box), title_tag_entry, TRUE, 0);

	title_desc = xmms_titlestring_descriptions("pafFetndgc", 2);
	gtk_widget_set_sensitive(title_desc, vorbis_cfg.tag_override);
	xmms_box_pack_start(GTK_BOX(title_tag_vbox), title_desc, FALSE, 0);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), title_frame, gtk_label_new(_("Title")));


	rg_frame = gtk_frame_new(_("ReplayGain Settings:"));

	rg_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(rg_vbox, 10);
	gtk_widget_set_margin_end(rg_vbox, 10);
	gtk_widget_set_margin_top(rg_vbox, 10);
	gtk_widget_set_margin_bottom(rg_vbox, 10);
	gtk_frame_set_child(GTK_FRAME(rg_frame), rg_vbox);

	rg_clip_switch = gtk_check_button_new_with_label(_("Enable Clipping Prevention"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_clip_switch), vorbis_cfg.use_anticlip);
	xmms_box_pack_start(GTK_BOX(rg_vbox), rg_clip_switch, FALSE, 0);

	rg_switch = gtk_check_button_new_with_label(_("Enable ReplayGain"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_switch), vorbis_cfg.use_replaygain);
	xmms_box_pack_start(GTK_BOX(rg_vbox), rg_switch, FALSE, 0);

	rg_type_frame = gtk_frame_new(_("ReplayGain Type:"));
	xmms_box_pack_start(GTK_BOX(rg_vbox), rg_type_frame, FALSE, 0);

	g_signal_connect(rg_switch, "toggled",
			 G_CALLBACK(rg_switch_cb), rg_type_frame);

	rg_type_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(rg_type_vbox, 5);
	gtk_widget_set_margin_end(rg_type_vbox, 5);
	gtk_widget_set_margin_top(rg_type_vbox, 5);
	gtk_widget_set_margin_bottom(rg_type_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(rg_type_frame), rg_type_vbox);

	rg_track_gain = gtk_check_button_new_with_label(_("use Track Gain/Peak"));
	if (vorbis_cfg.replaygain_mode == REPLAYGAIN_MODE_TRACK)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_track_gain), TRUE);
	else
		gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_track_gain), FALSE);
	xmms_box_pack_start(GTK_BOX(rg_type_vbox), rg_track_gain, FALSE, 0);

	rg_album_gain = gtk_check_button_new_with_label(_("use Album Gain/Peak"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(rg_album_gain),
				   GTK_CHECK_BUTTON(rg_track_gain));
	if (vorbis_cfg.replaygain_mode == REPLAYGAIN_MODE_ALBUM)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_album_gain), TRUE);
	else
		gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_album_gain), FALSE);
	xmms_box_pack_start(GTK_BOX(rg_type_vbox), rg_album_gain, FALSE, 0);

	if (!vorbis_cfg.use_replaygain)
		gtk_widget_set_sensitive(rg_type_frame, FALSE);

	rg_booster_switch = gtk_check_button_new_with_label(_("Enable 6dB Boost + Hard Limiting"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(rg_booster_switch), vorbis_cfg.use_booster);
	xmms_box_pack_start(GTK_BOX(rg_vbox), rg_booster_switch, FALSE, 0);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), rg_frame, gtk_label_new(_("ReplayGain")));


	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	xmms_box_pack_start(GTK_BOX(vbox), bbox, FALSE, 0);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(vorbis_configurewin_ok), NULL);
	xmms_box_pack_start(GTK_BOX(bbox), ok, TRUE, 0);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), vorbis_configurewin);
	xmms_box_pack_start(GTK_BOX(bbox), cancel, TRUE, 0);

	gtk_window_set_default_widget(GTK_WINDOW(vorbis_configurewin), ok);

	gtk_window_present(GTK_WINDOW(vorbis_configurewin));
}
