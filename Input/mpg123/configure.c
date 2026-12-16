#include "mpg123.h"
#include "libxmms/configfile.h"
#include "libxmms/dirbrowser.h"
#include "libxmms/xmms_paths.h"
#include "libxmms/titlestring.h"
#include "libxmms/util.h"

static GtkWidget *mpg123_configurewin = NULL;
static GtkWidget *vbox, *notebook;
static GtkWidget *decode_vbox, *decode_hbox1;
static GtkWidget *decode_res_frame, *decode_res_vbox, *decode_res_16, *decode_res_8;
static GtkWidget *decode_ch_frame, *decode_ch_vbox, *decode_ch_stereo, *decode_ch_mono;
static GtkWidget *decode_freq_frame, *decode_freq_vbox, *decode_freq_1to1,
         *decode_freq_1to2, *decode_freq_1to4;
static GtkWidget *option_frame, *option_vbox, *detect_by_content, *detect_by_extension, *detect_by_both;
static GtkAdjustment *streaming_size_adj, *streaming_pre_adj;
static GtkWidget *streaming_proxy_use, *streaming_proxy_host_entry;
static GtkWidget *streaming_proxy_port_entry, *streaming_save_use, *streaming_save_entry;
static GtkWidget *streaming_proxy_auth_use;
static GtkWidget *streaming_proxy_auth_pass_entry, *streaming_proxy_auth_user_entry;
static GtkWidget *streaming_proxy_auth_user_label, *streaming_proxy_auth_pass_label;
static GtkWidget *streaming_cast_title, *streaming_udp_title;
static GtkWidget *streaming_proxy_hbox, *streaming_proxy_auth_hbox, *streaming_save_dirbrowser;
static GtkWidget *streaming_save_hbox, *title_id3_box, *title_tag_desc;
static GtkWidget *title_override, *title_id3_entry, *title_id3v2_disable;

MPG123Config mpg123_cfg;

static void mpg123_widget_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void mpg123_configurewin_ok(GtkWidget * widget, gpointer data)
{
	ConfigFile *cfg;
	gchar *filename;

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(decode_res_16)))
		mpg123_cfg.resolution = 16;
	else if (gtk_check_button_get_active(GTK_CHECK_BUTTON(decode_res_8)))
		mpg123_cfg.resolution = 8;

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(decode_ch_stereo)))
		mpg123_cfg.channels = 2;
	else if (gtk_check_button_get_active(GTK_CHECK_BUTTON(decode_ch_mono)))
		mpg123_cfg.channels = 1;

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(decode_freq_1to1)))
		mpg123_cfg.downsample = 0;
	else if (gtk_check_button_get_active(GTK_CHECK_BUTTON(decode_freq_1to2)))
		mpg123_cfg.downsample = 1;
	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(decode_freq_1to4)))
		mpg123_cfg.downsample = 2;

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(detect_by_content)))
		mpg123_cfg.detect_by = DETECT_CONTENT;
	else if (gtk_check_button_get_active(GTK_CHECK_BUTTON(detect_by_extension)))
		mpg123_cfg.detect_by = DETECT_EXTENSION;
	else if (gtk_check_button_get_active(GTK_CHECK_BUTTON(detect_by_both)))
		mpg123_cfg.detect_by = DETECT_BOTH;
	else mpg123_cfg.detect_by = DETECT_EXTENSION;

	mpg123_cfg.http_buffer_size = (gint) gtk_adjustment_get_value(GTK_ADJUSTMENT(streaming_size_adj));
	mpg123_cfg.http_prebuffer = (gint) gtk_adjustment_get_value(GTK_ADJUSTMENT(streaming_pre_adj));

	mpg123_cfg.use_proxy = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_proxy_use));
	g_free(mpg123_cfg.proxy_host);
	mpg123_cfg.proxy_host = g_strdup(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_host_entry)));
	mpg123_cfg.proxy_port = atoi(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_port_entry)));

	mpg123_cfg.proxy_use_auth = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_proxy_auth_use));

	if(mpg123_cfg.proxy_user)
		g_free(mpg123_cfg.proxy_user);
	mpg123_cfg.proxy_user = NULL;
	if(strlen(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_auth_user_entry))) > 0)
		mpg123_cfg.proxy_user = g_strdup(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_auth_user_entry)));

	if(mpg123_cfg.proxy_pass)
		g_free(mpg123_cfg.proxy_pass);
	mpg123_cfg.proxy_pass = NULL;
	if(strlen(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_auth_pass_entry))) > 0)
		mpg123_cfg.proxy_pass = g_strdup(gtk_editable_get_text(GTK_EDITABLE(streaming_proxy_auth_pass_entry)));


	mpg123_cfg.save_http_stream = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_save_use));
	if (mpg123_cfg.save_http_path)
		g_free(mpg123_cfg.save_http_path);
	mpg123_cfg.save_http_path = g_strdup(gtk_editable_get_text(GTK_EDITABLE(streaming_save_entry)));

	mpg123_cfg.cast_title_streaming = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_cast_title));
	mpg123_cfg.use_udp_channel = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_udp_title));

	mpg123_cfg.title_override = gtk_check_button_get_active(GTK_CHECK_BUTTON(title_override));
	mpg123_cfg.disable_id3v2 = gtk_check_button_get_active(GTK_CHECK_BUTTON(title_id3v2_disable));
	g_free(mpg123_cfg.id3_format);
	mpg123_cfg.id3_format = g_strdup(gtk_editable_get_text(GTK_EDITABLE(title_id3_entry)));

	filename = xmms_user_path("config");
	cfg = xmms_cfg_open_file(filename);
	if (!cfg)
		cfg = xmms_cfg_new();
	xmms_cfg_write_int(cfg, "MPG123", "resolution", mpg123_cfg.resolution);
	xmms_cfg_write_int(cfg, "MPG123", "channels", mpg123_cfg.channels);
	xmms_cfg_write_int(cfg, "MPG123", "downsample", mpg123_cfg.downsample);
	xmms_cfg_write_int(cfg, "MPG123", "http_buffer_size", mpg123_cfg.http_buffer_size);
	xmms_cfg_write_int(cfg, "MPG123", "http_prebuffer", mpg123_cfg.http_prebuffer);
	xmms_cfg_write_boolean(cfg, "MPG123", "use_proxy", mpg123_cfg.use_proxy);
	xmms_cfg_write_string(cfg, "MPG123", "proxy_host", mpg123_cfg.proxy_host);
	xmms_cfg_write_int(cfg, "MPG123", "proxy_port", mpg123_cfg.proxy_port);
	xmms_cfg_write_boolean(cfg, "MPG123", "proxy_use_auth", mpg123_cfg.proxy_use_auth);
	if(mpg123_cfg.proxy_user)
		xmms_cfg_write_string(cfg, "MPG123", "proxy_user", mpg123_cfg.proxy_user);
	else
		xmms_cfg_remove_key(cfg, "MPG123", "proxy_user");
	if(mpg123_cfg.proxy_pass)
		xmms_cfg_write_string(cfg, "MPG123", "proxy_pass", mpg123_cfg.proxy_pass);
	else
		xmms_cfg_remove_key(cfg, "MPG123", "proxy_pass");
	xmms_cfg_write_boolean(cfg, "MPG123", "save_http_stream", mpg123_cfg.save_http_stream);
	xmms_cfg_write_string(cfg, "MPG123", "save_http_path", mpg123_cfg.save_http_path);
	xmms_cfg_write_boolean(cfg, "MPG123", "cast_title_streaming", mpg123_cfg.cast_title_streaming);
	xmms_cfg_write_boolean(cfg, "MPG123", "use_udp_channel", mpg123_cfg.use_udp_channel);
	xmms_cfg_write_boolean(cfg, "MPG123", "title_override", mpg123_cfg.title_override);
	xmms_cfg_write_boolean(cfg, "MPG123", "disable_id3v2", mpg123_cfg.disable_id3v2);
	xmms_cfg_write_string(cfg, "MPG123", "id3_format", mpg123_cfg.id3_format);
	xmms_cfg_write_int(cfg, "MPG123", "detect_by", mpg123_cfg.detect_by);
	xmms_cfg_write_file(cfg, filename);
	xmms_cfg_free(cfg);
	g_free(filename);
	gtk_window_destroy(GTK_WINDOW(mpg123_configurewin));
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
	if (!streaming_save_dirbrowser)
	{
		streaming_save_dirbrowser = xmms_create_dir_browser(_("Select the directory where you want to store the MPEG streams:"),
								    mpg123_cfg.save_http_path, GTK_SELECTION_SINGLE, streaming_save_dirbrowser_cb);
		g_signal_connect(streaming_save_dirbrowser, "destroy",
				 G_CALLBACK(mpg123_widget_destroyed),
				 &streaming_save_dirbrowser);
		gtk_window_set_transient_for(GTK_WINDOW(streaming_save_dirbrowser), GTK_WINDOW(mpg123_configurewin));
		gtk_widget_show(streaming_save_dirbrowser);
	}
}

static void streaming_save_use_cb(GtkWidget * w, gpointer data)
{
	gboolean save_stream;

	save_stream = gtk_check_button_get_active(GTK_CHECK_BUTTON(streaming_save_use));

	gtk_widget_set_sensitive(streaming_save_hbox, save_stream);
}

static void title_override_cb(GtkWidget * w, gpointer data)
{
	gboolean override;
	override = gtk_check_button_get_active(GTK_CHECK_BUTTON(title_override));
	gtk_widget_set_sensitive(title_id3_box, override);
	gtk_widget_set_sensitive(title_tag_desc, override);
}

static void configure_destroy(GtkWidget * w, gpointer data)
{
	if (streaming_save_dirbrowser)
		gtk_window_destroy(GTK_WINDOW(streaming_save_dirbrowser));
}

void mpg123_configure(void)
{
	GtkWidget *streaming_vbox;
	GtkWidget *streaming_buf_frame, *streaming_buf_hbox;
	GtkWidget *streaming_size_box, *streaming_size_label, *streaming_size_spin;
	GtkWidget *streaming_pre_box, *streaming_pre_label, *streaming_pre_spin;
	GtkWidget *streaming_proxy_frame, *streaming_proxy_vbox;
	GtkWidget *streaming_proxy_port_label, 	*streaming_proxy_host_label;
	GtkWidget *streaming_save_frame, *streaming_save_vbox;
	GtkWidget *streaming_save_label, *streaming_save_browse;
	GtkWidget *streaming_cast_frame, *streaming_cast_vbox;
	GtkWidget *title_frame, *title_id3_vbox, *title_id3_label;
	GtkWidget *bbox, *ok, *cancel;

	char *temp;

	if (mpg123_configurewin != NULL)
	{
		gtk_window_present(GTK_WINDOW(mpg123_configurewin));
		return;
	}
	mpg123_configurewin = gtk_window_new();
	g_signal_connect(mpg123_configurewin, "destroy",
			 G_CALLBACK(mpg123_widget_destroyed),
			 &mpg123_configurewin);
	g_signal_connect(mpg123_configurewin, "destroy",
			 G_CALLBACK(configure_destroy), &mpg123_configurewin);
	gtk_window_set_title(GTK_WINDOW(mpg123_configurewin), _("MPG123 Configuration"));
	gtk_window_set_resizable(GTK_WINDOW(mpg123_configurewin), FALSE);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(mpg123_configurewin), vbox);

	notebook = gtk_notebook_new();
	xmms_box_pack_start(GTK_BOX(vbox), notebook, TRUE, 0);

	decode_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(decode_vbox, 5);
	gtk_widget_set_margin_end(decode_vbox, 5);
	gtk_widget_set_margin_top(decode_vbox, 5);
	gtk_widget_set_margin_bottom(decode_vbox, 5);

	decode_hbox1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(decode_hbox1), TRUE);
	xmms_box_pack_start(GTK_BOX(decode_vbox), decode_hbox1, FALSE, 0);

	decode_res_frame = gtk_frame_new(_("Resolution:"));
	xmms_box_pack_start(GTK_BOX(decode_hbox1), decode_res_frame, TRUE, 0);

	decode_res_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(decode_res_vbox, 5);
	gtk_widget_set_margin_end(decode_res_vbox, 5);
	gtk_widget_set_margin_top(decode_res_vbox, 5);
	gtk_widget_set_margin_bottom(decode_res_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(decode_res_frame), decode_res_vbox);

	decode_res_16 = gtk_check_button_new_with_label(_("16 bit"));
	if (mpg123_cfg.resolution == 16)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(decode_res_16), TRUE);
	xmms_box_pack_start(GTK_BOX(decode_res_vbox), decode_res_16, FALSE, 0);

	decode_res_8 = gtk_check_button_new_with_label(_("8 bit"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(decode_res_8), GTK_CHECK_BUTTON(decode_res_16));
	if (mpg123_cfg.resolution == 8)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(decode_res_8), TRUE);

	xmms_box_pack_start(GTK_BOX(decode_res_vbox), decode_res_8, FALSE, 0);

	decode_ch_frame = gtk_frame_new(_("Channels:"));
	xmms_box_pack_start(GTK_BOX(decode_hbox1), decode_ch_frame, TRUE, 0);

	decode_ch_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(decode_ch_vbox, 5);
	gtk_widget_set_margin_end(decode_ch_vbox, 5);
	gtk_widget_set_margin_top(decode_ch_vbox, 5);
	gtk_widget_set_margin_bottom(decode_ch_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(decode_ch_frame), decode_ch_vbox);

	decode_ch_stereo = gtk_check_button_new_with_label(_("Stereo (if available)"));
	if (mpg123_cfg.channels == 2)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(decode_ch_stereo), TRUE);

	xmms_box_pack_start(GTK_BOX(decode_ch_vbox), decode_ch_stereo, FALSE, 0);

	decode_ch_mono = gtk_check_button_new_with_label(_("Mono"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(decode_ch_mono), GTK_CHECK_BUTTON(decode_ch_stereo));
	if (mpg123_cfg.channels == 1)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(decode_ch_mono), TRUE);

	xmms_box_pack_start(GTK_BOX(decode_ch_vbox), decode_ch_mono, FALSE, 0);

	decode_freq_frame = gtk_frame_new(_("Down sample:"));
	xmms_box_pack_start(GTK_BOX(decode_vbox), decode_freq_frame, FALSE, 0);

	decode_freq_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(decode_freq_vbox, 5);
	gtk_widget_set_margin_end(decode_freq_vbox, 5);
	gtk_widget_set_margin_top(decode_freq_vbox, 5);
	gtk_widget_set_margin_bottom(decode_freq_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(decode_freq_frame), decode_freq_vbox);

	decode_freq_1to1 = gtk_check_button_new_with_label(_("1:1 (44 kHz)"));
	if (mpg123_cfg.downsample == 0)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(decode_freq_1to1), TRUE);
	xmms_box_pack_start(GTK_BOX(decode_freq_vbox), decode_freq_1to1, FALSE, 0);

	decode_freq_1to2 = gtk_check_button_new_with_label(_("1:2 (22 kHz)"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(decode_freq_1to2), GTK_CHECK_BUTTON(decode_freq_1to1));
	if (mpg123_cfg.downsample == 1)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(decode_freq_1to2), TRUE);
	xmms_box_pack_start(GTK_BOX(decode_freq_vbox), decode_freq_1to2, FALSE, 0);

	decode_freq_1to4 = gtk_check_button_new_with_label(_("1:4 (11 kHz)"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(decode_freq_1to4), GTK_CHECK_BUTTON(decode_freq_1to1));
	if (mpg123_cfg.downsample == 2)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(decode_freq_1to4), TRUE);

	xmms_box_pack_start(GTK_BOX(decode_freq_vbox), decode_freq_1to4, FALSE, 0);


	option_frame = gtk_frame_new(_("Options"));
	xmms_box_pack_start(GTK_BOX(decode_vbox), option_frame, FALSE, 0);

	option_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(option_vbox, 5);
	gtk_widget_set_margin_end(option_vbox, 5);
	gtk_widget_set_margin_top(option_vbox, 5);
	gtk_widget_set_margin_bottom(option_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(option_frame), option_vbox);

	detect_by_content = gtk_check_button_new_with_label(_("Content"));

	detect_by_extension = gtk_check_button_new_with_label(_("Extension"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(detect_by_extension), GTK_CHECK_BUTTON(detect_by_content));

	detect_by_both = gtk_check_button_new_with_label(_("Extension and content"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(detect_by_both), GTK_CHECK_BUTTON(detect_by_content));

	switch (mpg123_cfg.detect_by)
	{
		case DETECT_CONTENT:
			gtk_check_button_set_active(GTK_CHECK_BUTTON(detect_by_content), TRUE);
			break;
		case DETECT_BOTH:
			gtk_check_button_set_active(GTK_CHECK_BUTTON(detect_by_both), TRUE);
			break;
		case DETECT_EXTENSION:
		default:
			gtk_check_button_set_active(GTK_CHECK_BUTTON(detect_by_extension), TRUE);
			break;
	}

	xmms_box_pack_start(GTK_BOX(option_vbox), detect_by_content, FALSE, 0);
	xmms_box_pack_start(GTK_BOX(option_vbox), detect_by_extension, FALSE, 0);
	xmms_box_pack_start(GTK_BOX(option_vbox), detect_by_both, FALSE, 0);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), decode_vbox, gtk_label_new(_("Decoder")));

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
	streaming_size_adj = gtk_adjustment_new(mpg123_cfg.http_buffer_size, 4, 4096, 4, 4, 4);
	streaming_size_spin = gtk_spin_button_new(GTK_ADJUSTMENT(streaming_size_adj), 8, 0);
	gtk_widget_set_size_request(streaming_size_spin, 60, -1);
	xmms_box_pack_start(GTK_BOX(streaming_size_box), streaming_size_spin, FALSE, 0);

	streaming_pre_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	xmms_box_pack_start(GTK_BOX(streaming_buf_hbox), streaming_pre_box, TRUE, 0);
	streaming_pre_label = gtk_label_new(_("Pre-buffer (percent):"));
	xmms_box_pack_start(GTK_BOX(streaming_pre_box), streaming_pre_label, FALSE, 0);
	streaming_pre_adj = gtk_adjustment_new(mpg123_cfg.http_prebuffer, 0, 90, 1, 1, 1);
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
	gtk_check_button_set_active(GTK_CHECK_BUTTON(streaming_proxy_use), mpg123_cfg.use_proxy);
	g_signal_connect(streaming_proxy_use, "toggled", G_CALLBACK(proxy_use_cb), NULL);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_vbox), streaming_proxy_use, FALSE, 0);

	streaming_proxy_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_sensitive(streaming_proxy_hbox, mpg123_cfg.use_proxy);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_vbox), streaming_proxy_hbox, FALSE, 0);

	streaming_proxy_host_label = gtk_label_new(_("Host:"));
	xmms_box_pack_start(GTK_BOX(streaming_proxy_hbox), streaming_proxy_host_label, FALSE, 0);

	streaming_proxy_host_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(streaming_proxy_host_entry), mpg123_cfg.proxy_host);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_hbox), streaming_proxy_host_entry, TRUE, 0);

	streaming_proxy_port_label = gtk_label_new(_("Port:"));
	xmms_box_pack_start(GTK_BOX(streaming_proxy_hbox), streaming_proxy_port_label, FALSE, 0);

	streaming_proxy_port_entry = gtk_entry_new();
	gtk_widget_set_size_request(streaming_proxy_port_entry, 50, -1);
	temp = g_strdup_printf("%d", mpg123_cfg.proxy_port);
	gtk_editable_set_text(GTK_EDITABLE(streaming_proxy_port_entry), temp);
	g_free(temp);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_hbox), streaming_proxy_port_entry, FALSE, 0);

	streaming_proxy_auth_use = gtk_check_button_new_with_label(_("Use authentication"));
	gtk_widget_set_sensitive(streaming_proxy_auth_use, mpg123_cfg.use_proxy);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(streaming_proxy_auth_use), mpg123_cfg.proxy_use_auth);
	g_signal_connect(streaming_proxy_auth_use, "toggled", G_CALLBACK(proxy_auth_use_cb), NULL);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_vbox), streaming_proxy_auth_use, FALSE, 0);

	streaming_proxy_auth_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_sensitive(streaming_proxy_auth_hbox, mpg123_cfg.use_proxy && mpg123_cfg.proxy_use_auth);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_vbox), streaming_proxy_auth_hbox, FALSE, 0);

	streaming_proxy_auth_user_label = gtk_label_new(_("Username:"));
	xmms_box_pack_start(GTK_BOX(streaming_proxy_auth_hbox), streaming_proxy_auth_user_label, FALSE, 0);

	streaming_proxy_auth_user_entry = gtk_entry_new();
	if(mpg123_cfg.proxy_user)
		gtk_editable_set_text(GTK_EDITABLE(streaming_proxy_auth_user_entry), mpg123_cfg.proxy_user);
	xmms_box_pack_start(GTK_BOX(streaming_proxy_auth_hbox), streaming_proxy_auth_user_entry, TRUE, 0);

	streaming_proxy_auth_pass_label = gtk_label_new(_("Password:"));
	xmms_box_pack_start(GTK_BOX(streaming_proxy_auth_hbox), streaming_proxy_auth_pass_label, FALSE, 0);

	streaming_proxy_auth_pass_entry = gtk_entry_new();
	if(mpg123_cfg.proxy_pass)
		gtk_editable_set_text(GTK_EDITABLE(streaming_proxy_auth_pass_entry), mpg123_cfg.proxy_pass);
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
	gtk_check_button_set_active(GTK_CHECK_BUTTON(streaming_save_use), mpg123_cfg.save_http_stream);
	g_signal_connect(streaming_save_use, "toggled", G_CALLBACK(streaming_save_use_cb), NULL);
	xmms_box_pack_start(GTK_BOX(streaming_save_vbox), streaming_save_use, FALSE, 0);

	streaming_save_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_sensitive(streaming_save_hbox, mpg123_cfg.save_http_stream);
	xmms_box_pack_start(GTK_BOX(streaming_save_vbox), streaming_save_hbox, FALSE, 0);

	streaming_save_label = gtk_label_new(_("Path:"));
	xmms_box_pack_start(GTK_BOX(streaming_save_hbox), streaming_save_label, FALSE, 0);

	streaming_save_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(streaming_save_entry), mpg123_cfg.save_http_path);
	xmms_box_pack_start(GTK_BOX(streaming_save_hbox), streaming_save_entry, TRUE, 0);

	streaming_save_browse = gtk_button_new_with_label(_("Browse"));
	g_signal_connect(streaming_save_browse, "clicked", G_CALLBACK(streaming_save_browse_cb), NULL);
	xmms_box_pack_start(GTK_BOX(streaming_save_hbox), streaming_save_browse, FALSE, 0);

	streaming_cast_frame = gtk_frame_new(_("SHOUT/Icecast:"));
	xmms_box_pack_start(GTK_BOX(streaming_vbox), streaming_cast_frame, FALSE, 0);

	streaming_cast_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_box_set_homogeneous(GTK_BOX(streaming_cast_vbox), TRUE);
	gtk_widget_set_margin_start(streaming_cast_vbox, 5);
	gtk_widget_set_margin_end(streaming_cast_vbox, 5);
	gtk_widget_set_margin_top(streaming_cast_vbox, 5);
	gtk_widget_set_margin_bottom(streaming_cast_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(streaming_cast_frame), streaming_cast_vbox);

	streaming_cast_title = gtk_check_button_new_with_label(_("Enable SHOUT/Icecast title streaming"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(streaming_cast_title), mpg123_cfg.cast_title_streaming);
	xmms_box_pack_start(GTK_BOX(streaming_cast_vbox), streaming_cast_title, FALSE, 0);

	streaming_udp_title = gtk_check_button_new_with_label(_("Enable Icecast Metadata UDP Channel"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(streaming_udp_title), mpg123_cfg.use_udp_channel);
	xmms_box_pack_start(GTK_BOX(streaming_cast_vbox), streaming_udp_title, FALSE, 0);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), streaming_vbox, gtk_label_new(_("Streaming")));

	title_frame = gtk_frame_new(_("ID3 Tags:"));

	title_id3_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(title_id3_vbox, 10);
	gtk_widget_set_margin_end(title_id3_vbox, 10);
	gtk_widget_set_margin_top(title_id3_vbox, 10);
	gtk_widget_set_margin_bottom(title_id3_vbox, 10);
	gtk_frame_set_child(GTK_FRAME(title_frame), title_id3_vbox);

	title_id3v2_disable = gtk_check_button_new_with_label(_("Disable ID3V2 tags"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(title_id3v2_disable),
				     mpg123_cfg.disable_id3v2);
	xmms_box_pack_start(GTK_BOX(title_id3_vbox), title_id3v2_disable, FALSE, 0);

	title_override = gtk_check_button_new_with_label(_("Override generic titles"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(title_override), mpg123_cfg.title_override);
	g_signal_connect(title_override, "toggled", G_CALLBACK(title_override_cb), NULL);
	xmms_box_pack_start(GTK_BOX(title_id3_vbox), title_override, FALSE, 0);

	title_id3_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_sensitive(title_id3_box, mpg123_cfg.title_override);
	xmms_box_pack_start(GTK_BOX(title_id3_vbox), title_id3_box, FALSE, 0);

	title_id3_label = gtk_label_new(_("ID3 format:"));
	xmms_box_pack_start(GTK_BOX(title_id3_box), title_id3_label, FALSE, 0);

	title_id3_entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(title_id3_entry), mpg123_cfg.id3_format);
	xmms_box_pack_start(GTK_BOX(title_id3_box), title_id3_entry, TRUE, 0);

	title_tag_desc = xmms_titlestring_descriptions("pafFetnygc", 2);
	gtk_widget_set_sensitive(title_tag_desc, mpg123_cfg.title_override);
	xmms_box_pack_start(GTK_BOX(title_id3_vbox), title_tag_desc, FALSE, 0);
	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), title_frame, gtk_label_new(_("Title")));

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	xmms_box_pack_start(GTK_BOX(vbox), bbox, FALSE, 0);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(mpg123_configurewin_ok), NULL);
	xmms_box_pack_start(GTK_BOX(bbox), ok, TRUE, 0);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
					 G_CALLBACK(gtk_window_destroy), mpg123_configurewin);
	xmms_box_pack_start(GTK_BOX(bbox), cancel, TRUE, 0);
	gtk_window_set_default_widget(GTK_WINDOW(mpg123_configurewin), ok);

	gtk_window_present(GTK_WINDOW(mpg123_configurewin));
}
