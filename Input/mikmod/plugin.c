#include "xmms/i18n.h"
#include "mikmod-plugin.h"
#include "libxmms/configfile.h"
#include "libxmms/util.h"
#include "libxmms/titlestring.h"
#include <gtk/gtk.h>

#include "mikmod.xpm"

static void init(void);
static int is_our_file(char *filename);
extern InputPlugin mikmod_ip;
static void play_file(char *filename);
static int get_time(void);
static void stop(void);
static void *play_loop(void *arg);
static void mod_pause(short p);
static void seek(int time);
static void aboutbox(void);
static void get_song_info(char *filename, char **title, int *length);
static void configure();
static void config_ok(GtkWidget * widget, gpointer data);

static void mikmod_widget_destroyed(GtkWidget * widget, gpointer data);

static pthread_t decode_thread;

MIKMODConfig mikmod_cfg;
extern gboolean mikmod_xmms_audio_error;

static MODULE *mf = NULL;

static gboolean cfg_extspd = 1;
static gboolean cfg_panning = 1;
static gboolean cfg_wrap = 0;
static gboolean cfg_loop = 0;
gboolean mikmod_going = 1;

static GtkWidget *Res_16, *Res_8, *Chan_ST, *Chan_MO;

static GtkWidget *Sample_44, *Sample_22, *Sample_11, *Curious_Check, *Surrond_Check, *Fadeout_Check, *Interp_Check;

static GtkWidget *Titles_Check;

static GtkAdjustment *pansep_adj;

static GtkWidget *mikmod_conf_window = NULL, *about_window = NULL;

static void *play_loop(void *arg);
static void config_ok(GtkWidget * widget, gpointer data);

static void mikmod_widget_destroyed(GtkWidget * widget, gpointer data);


static void aboutbox()
{
	GtkWidget *dialog_vbox1;
	GtkWidget *hbox1;
	GtkWidget *label1;
	GtkWidget *about_exit;
	GtkWidget *pixmapwid;
	GdkTexture *texture;

	if (!about_window)
	{
		about_window = gtk_dialog_new();
		gtk_window_set_title(GTK_WINDOW(about_window), _("About mikmod plugin"));
		gtk_window_set_resizable(GTK_WINDOW(about_window), FALSE);
		g_signal_connect(about_window, "destroy",
				 G_CALLBACK(mikmod_widget_destroyed),
				 &about_window);

		dialog_vbox1 = gtk_dialog_get_content_area(
			GTK_DIALOG(about_window));
		gtk_widget_set_margin_start(dialog_vbox1, 15);
		gtk_widget_set_margin_end(dialog_vbox1, 15);
		gtk_widget_set_margin_top(dialog_vbox1, 15);
		gtk_widget_set_margin_bottom(dialog_vbox1, 15);

		hbox1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		gtk_widget_set_margin_start(hbox1, 5);
		gtk_widget_set_margin_end(hbox1, 5);
		gtk_widget_set_margin_top(hbox1, 5);
		gtk_widget_set_margin_bottom(hbox1, 5);
		gtk_box_append(GTK_BOX(dialog_vbox1), hbox1);

		texture = gdk_texture_new_for_pixbuf(
			gdk_pixbuf_new_from_xpm_data((const char **) mikmod_xpm));
		pixmapwid = gtk_image_new_from_paintable(GDK_PAINTABLE(texture));
		gtk_box_append(GTK_BOX(hbox1), pixmapwid);

		label1 = gtk_label_new(_("Mikmod Plugin\nhttp://www.multimania.com/miodrag/mikmod/\nPorted to xmms by J. Nick Koston"));
		gtk_box_append(GTK_BOX(hbox1), label1);

		about_exit = gtk_button_new_with_label(_("OK"));
		g_signal_connect_swapped(about_exit, "clicked",
					 G_CALLBACK(gtk_window_destroy),
					 about_window);
		gtk_widget_set_margin_start(about_exit, 10);
		gtk_widget_set_margin_end(about_exit, 10);
		gtk_widget_set_margin_top(about_exit, 10);
		gtk_widget_set_margin_bottom(about_exit, 10);
		gtk_widget_set_halign(about_exit, GTK_ALIGN_END);
		gtk_box_append(GTK_BOX(dialog_vbox1), about_exit);

		gtk_window_present(GTK_WINDOW(about_window));
	}
	else
	{
		gtk_window_present(GTK_WINDOW(about_window));
	}

}

static void stop(void)
{
	if (mikmod_going)
	{
		mikmod_going = 0;
		pthread_join(decode_thread, NULL);
	}
}

static void seek(int time)
{
	return;
}

static void mod_pause(short p)
{
	mikmod_ip.output->pause(p);
}

static int get_time(void)
{
	if (mikmod_xmms_audio_error)
		return -2;
	if (!mikmod_going)
		return -1;
	if(!Player_Active() && !mikmod_ip.output->buffer_playing())
		return -1;
	return mikmod_ip.output->output_time();
}

InputPlugin *get_iplugin_info(void)
{
	mikmod_ip.description = g_strdup_printf(_("MikMod Player %s"), VERSION);
	return &mikmod_ip;
}

static void init(void)
{

	ConfigFile *cfg;

	md_device = 0;
	md_reverb = 0;

	mikmod_cfg.mixing_freq = SAMPLE_FREQ_44;
	mikmod_cfg.volumefadeout = 0;
	mikmod_cfg.surround = 0;
	mikmod_cfg.force8bit = 0;
	mikmod_cfg.hidden_patterns = 0;
	mikmod_cfg.force_mono = 0;
	mikmod_cfg.interpolation = TRUE;
	mikmod_cfg.filename_titles = 0;
	mikmod_cfg.def_pansep = 64;
	if ((cfg = xmms_cfg_open_default_file()) != NULL)
	{
		xmms_cfg_read_int(cfg, "MIKMOD", "mixing_freq", &mikmod_cfg.mixing_freq);
		xmms_cfg_read_int(cfg, "MIKMOD", "volumefadeout", &mikmod_cfg.volumefadeout);
		xmms_cfg_read_int(cfg, "MIKMOD", "surround", &mikmod_cfg.surround);
		xmms_cfg_read_int(cfg, "MIKMOD", "force8bit", &mikmod_cfg.force8bit);
		xmms_cfg_read_int(cfg, "MIKMOD", "hidden_patterns", &mikmod_cfg.hidden_patterns);
		xmms_cfg_read_int(cfg, "MIKMOD", "force_mono", &mikmod_cfg.force_mono);
		xmms_cfg_read_int(cfg, "MIKMOD", "interpolation", &mikmod_cfg.interpolation);
		xmms_cfg_read_int(cfg, "MIKMOD", "filename_titles", &mikmod_cfg.filename_titles);
		xmms_cfg_read_int(cfg, "MIKMOD", "default_panning", &mikmod_cfg.def_pansep);
		xmms_cfg_free(cfg);
	}
	MikMod_RegisterAllLoaders();
	MikMod_RegisterDriver(&drv_xmms);
}

static int is_our_file(char *filename)
{
	char *ext, *tmp;

	tmp = strrchr(filename, '/');
	ext = strrchr(filename, '.');

	if (ext)
	{
		if (!strcasecmp(ext, ".669"))
			return 1;
		if (!strcasecmp(ext, ".amf"))
			return 1;
		if (!strcasecmp(ext, ".dsm"))
			return 1;
		if (!strcasecmp(ext, ".far"))
			return 1;
		if (!strcasecmp(ext, ".it"))
			return 1;
		if (!strcasecmp(ext, ".m15"))
			return 1;
		if (!strcasecmp(ext, ".med"))
			return 1;
		if (!strcasecmp(ext, ".mod"))
			return 1;
		if (!strcasecmp(ext, ".mtm"))
			return 1;
		if (!strcasecmp(ext, ".s3m"))
			return 1;
		if (!strcasecmp(ext, ".stm"))
			return 1;
		if (!strcasecmp(ext, ".ult"))
			return 1;
		if (!strcasecmp(ext, ".xm"))
			return 1;
		if (!strcasecmp(ext, ".imf"))
			return 1;
		if (!strcasecmp(ext, ".gdm"))
			return 1;
		if (!strcasecmp(ext, ".stx"))
			return 1;
	}

	if (tmp)
	{
		if(!strncasecmp("/mod.", tmp, 5))
			return 1;
	}

	return 0;
}


static gchar *get_title(gchar *filename)
{
	TitleInput *input;
	gchar *temp, *ext, *title;
	if(((temp = Player_LoadTitle(filename)) != NULL) &&
	    (mikmod_cfg.filename_titles == 0))
		title = g_strdup(temp);
	else
	{
		XMMS_NEW_TITLEINPUT(input);

		temp = g_strdup(filename);
		ext = strrchr(temp, '.');
		if (ext)
			*ext = '\0';
		input->file_name = g_basename(temp);
		input->file_ext = ext ? ext+1 : NULL;
		input->file_path = temp;

		title = xmms_get_titlestring(xmms_get_gentitle_format(),
					     input);
		if ( title == NULL )
			title = g_strdup(input->file_name);

		g_free(temp);
		g_free(input);
	}

	return title;
}

static void get_song_info(char *filename, char **title, int *length)
{
	(*title) = get_title(filename);
	(*length) = -1;
}

static void play_file(char *filename)
{
	int cfg_maxchn = 128;
	int uservolume = 128;
	int channelcnt = 1;
	int format = FMT_U8;
	FILE *f;

	gchar *titletemp;

	if(!(f = fopen(filename,"rb")))
	{
		mikmod_going = 0;
		return;
	}
	fclose(f);

	mikmod_xmms_audio_error = FALSE;
	mikmod_going = 1;

	switch (mikmod_cfg.mixing_freq)
	{
		case SAMPLE_FREQ_22:
			md_mixfreq = 22050;
			break;
		case SAMPLE_FREQ_11:
			md_mixfreq = 11025;
			break;
		default:
			md_mixfreq = 44100;
			break;
	}

	md_mode = DMODE_SOFT_MUSIC;
	if ((mikmod_cfg.surround == 1))
	{
		md_mode |= DMODE_SURROUND;
	}
	if ((mikmod_cfg.force8bit == 0))
	{
		format = FMT_S16_NE;
		md_mode |= DMODE_16BITS;
	}
	if ((mikmod_cfg.force_mono == 0))
	{
		channelcnt = DMODE_STEREO;
		md_mode |= DMODE_STEREO;
	}
	if ((mikmod_cfg.interpolation == 1))
	{
		md_mode |= DMODE_INTERP;
	}
	md_pansep = mikmod_cfg.def_pansep;

#if (LIBMIKMOD_VERSION > 0x30106)
	MikMod_Init("");
#else
	MikMod_Init();
#endif
	if (!(mf = Player_Load(filename, cfg_maxchn, mikmod_cfg.hidden_patterns)))
	{
		playlist_notify_info_text_set_identity(playlist_notify_playback_identity(), _("Couldn't load mod"));
		mikmod_going = 0;
		return;
	}
	mf->extspd = cfg_extspd;
	mf->panflag = cfg_panning;
	mf->wrap = cfg_wrap;
	mf->loop = cfg_loop;
	mf->fadeout = mikmod_cfg.volumefadeout;

	Player_Start(mf);

	if (mf->volume > uservolume)
		Player_SetVolume(uservolume);


	titletemp = get_title(filename);
	playlist_set_info_identity(playlist_notify_playback_identity(), titletemp, -1, ((mf->bpm * 1000)), md_mixfreq, channelcnt);
	free(titletemp);

	pthread_create(&decode_thread, NULL, play_loop, NULL);
	return;

}

static void *play_loop(void *arg)
{
	while (mikmod_going)
	{
		if (Player_Active())
			drv_xmms.Update();
		else
		{
			xmms_usleep(10000);
		}

	}
	Player_Stop();
	Player_Free(mf);

	mikmod_going = 0;
	MikMod_Exit();
	pthread_exit(NULL);
}

static void configure()
{
	GtkWidget *notebook1, *vbox, *vbox1, *hbox1, *Resolution_Frame, *vbox4;
	GtkWidget *Channels_Frame, *vbox5, *Downsample_Frame, *vbox3;
	GtkWidget *vbox6, *Quality_Label, *Options_Label;
	GtkWidget *pansep_label, *pansep_hscale;
	GtkWidget *bbox, *ok, *cancel;

	if (!mikmod_conf_window)
	{
		mikmod_conf_window = gtk_window_new();
		gtk_window_set_title(GTK_WINDOW(mikmod_conf_window), _("MikMod Configuration"));
		gtk_window_set_resizable(GTK_WINDOW(mikmod_conf_window), FALSE);
		g_signal_connect(mikmod_conf_window, "destroy",
				 G_CALLBACK(mikmod_widget_destroyed),
				 &mikmod_conf_window);

		vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
		gtk_widget_set_margin_start(vbox, 10);
		gtk_widget_set_margin_end(vbox, 10);
		gtk_widget_set_margin_top(vbox, 10);
		gtk_widget_set_margin_bottom(vbox, 10);
		gtk_window_set_child(GTK_WINDOW(mikmod_conf_window), vbox);

		notebook1 = gtk_notebook_new();
		xmms_box_pack_start(GTK_BOX(vbox), notebook1, TRUE, 0);
		gtk_widget_set_margin_start(notebook1, 3);
		gtk_widget_set_margin_end(notebook1, 3);
		gtk_widget_set_margin_top(notebook1, 3);
		gtk_widget_set_margin_bottom(notebook1, 3);

		vbox1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

		hbox1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		xmms_box_pack_start(GTK_BOX(vbox1), hbox1, TRUE, 0);

		Resolution_Frame = gtk_frame_new(_("Resolution:"));
		xmms_box_pack_start(GTK_BOX(hbox1), Resolution_Frame, TRUE, 0);

		vbox4 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
		gtk_widget_set_margin_start(vbox4, 5);
		gtk_widget_set_margin_end(vbox4, 5);
		gtk_widget_set_margin_top(vbox4, 5);
		gtk_widget_set_margin_bottom(vbox4, 5);
		gtk_frame_set_child(GTK_FRAME(Resolution_Frame), vbox4);

		Res_16 = gtk_check_button_new_with_label(_("16 bit"));
		xmms_box_pack_start(GTK_BOX(vbox4), Res_16, TRUE, 0);
		if (mikmod_cfg.force8bit == 0)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Res_16), TRUE);

		Res_8 = gtk_check_button_new_with_label(_("8 bit"));
		gtk_check_button_set_group(GTK_CHECK_BUTTON(Res_8),
				   GTK_CHECK_BUTTON(Res_16));
		xmms_box_pack_start(GTK_BOX(vbox4), Res_8, TRUE, 0);
		if (mikmod_cfg.force8bit == 1)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Res_8), TRUE);

		Channels_Frame = gtk_frame_new(_("Channels:"));
		xmms_box_pack_start(GTK_BOX(hbox1), Channels_Frame, TRUE, 0);

		vbox5 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
		gtk_widget_set_margin_start(vbox5, 5);
		gtk_widget_set_margin_end(vbox5, 5);
		gtk_widget_set_margin_top(vbox5, 5);
		gtk_widget_set_margin_bottom(vbox5, 5);
		gtk_frame_set_child(GTK_FRAME(Channels_Frame), vbox5);

		Chan_ST = gtk_check_button_new_with_label(_("Stereo"));
		xmms_box_pack_start(GTK_BOX(vbox5), Chan_ST, TRUE, 0);
		if (mikmod_cfg.force_mono == 0)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Chan_ST), TRUE);

		Chan_MO = gtk_check_button_new_with_label(_("Mono"));
		gtk_check_button_set_group(GTK_CHECK_BUTTON(Chan_MO),
				   GTK_CHECK_BUTTON(Chan_ST));
		xmms_box_pack_start(GTK_BOX(vbox5), Chan_MO, TRUE, 0);
		if (mikmod_cfg.force_mono == 1)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Chan_MO), TRUE);

		Downsample_Frame = gtk_frame_new(_("Downsample:"));
		xmms_box_pack_start(GTK_BOX(vbox1), Downsample_Frame, TRUE, 0);

		vbox3 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
		gtk_widget_set_margin_start(vbox3, 5);
		gtk_widget_set_margin_end(vbox3, 5);
		gtk_widget_set_margin_top(vbox3, 5);
		gtk_widget_set_margin_bottom(vbox3, 5);
		gtk_frame_set_child(GTK_FRAME(Downsample_Frame), vbox3);

		Sample_44 = gtk_check_button_new_with_label(_("1:1 (44 kHz)"));
		xmms_box_pack_start(GTK_BOX(vbox3), Sample_44, TRUE, 0);

		if (mikmod_cfg.mixing_freq == SAMPLE_FREQ_44)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Sample_44), TRUE);

		Sample_22 = gtk_check_button_new_with_label(_("1:2 (22 kHz)"));
		gtk_check_button_set_group(GTK_CHECK_BUTTON(Sample_22),
				   GTK_CHECK_BUTTON(Sample_44));
		xmms_box_pack_start(GTK_BOX(vbox3), Sample_22, TRUE, 0);
		if (mikmod_cfg.mixing_freq == SAMPLE_FREQ_22)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Sample_22), TRUE);

		Sample_11 = gtk_check_button_new_with_label(_("1:4 (11 kHz)"));
		gtk_check_button_set_group(GTK_CHECK_BUTTON(Sample_11),
				   GTK_CHECK_BUTTON(Sample_44));
		xmms_box_pack_start(GTK_BOX(vbox3), Sample_11, TRUE, 0);
		if (mikmod_cfg.mixing_freq == SAMPLE_FREQ_11)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Sample_11), TRUE);

		vbox6 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

		Curious_Check = gtk_check_button_new_with_label(_("Look for hidden patterns in modules "));
		xmms_box_pack_start(GTK_BOX(vbox6), Curious_Check, TRUE, 0);
		if (mikmod_cfg.hidden_patterns == 1)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Curious_Check), TRUE);

		Surrond_Check = gtk_check_button_new_with_label(_("Use surround mixing"));
		xmms_box_pack_start(GTK_BOX(vbox6), Surrond_Check, TRUE, 0);
		if (mikmod_cfg.surround == 1)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Surrond_Check), TRUE);

		Fadeout_Check = gtk_check_button_new_with_label(_("Force volume fade at the end of the module"));
		xmms_box_pack_start(GTK_BOX(vbox6), Fadeout_Check, TRUE, 0);
		if (mikmod_cfg.volumefadeout == 1)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Fadeout_Check), TRUE);

		Interp_Check = gtk_check_button_new_with_label(_("Use interpolation"));
		xmms_box_pack_start(GTK_BOX(vbox6), Interp_Check, TRUE, 0);
		if (mikmod_cfg.interpolation == 1)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Interp_Check), TRUE);

		Titles_Check = gtk_check_button_new_with_label(_("Always use filename as title"));
		xmms_box_pack_start(GTK_BOX(vbox6), Titles_Check, TRUE, 0);
		if (mikmod_cfg.filename_titles == 1)
			gtk_check_button_set_active(GTK_CHECK_BUTTON(Titles_Check), TRUE);

		pansep_label = gtk_label_new(_("Default panning separation"));
		xmms_box_pack_start(GTK_BOX(vbox6), pansep_label, TRUE, 0);

		pansep_adj = gtk_adjustment_new(mikmod_cfg.def_pansep, 0.0, 129.0, 1.0, 8.0, 1.0);
		pansep_hscale = gtk_scale_new(GTK_ORIENTATION_HORIZONTAL,
				GTK_ADJUSTMENT(pansep_adj));
		gtk_scale_set_digits(GTK_SCALE(pansep_hscale), 0);
		gtk_scale_set_draw_value(GTK_SCALE(pansep_hscale), TRUE);
		gtk_scale_set_value_pos(GTK_SCALE(pansep_hscale), GTK_POS_BOTTOM);
		xmms_box_pack_start(GTK_BOX(vbox6), pansep_hscale, TRUE, 0);

		Quality_Label = gtk_label_new(_("Quality"));
		gtk_notebook_append_page(GTK_NOTEBOOK(notebook1), vbox1, Quality_Label);

		Options_Label = gtk_label_new(_("Options"));
		gtk_notebook_append_page(GTK_NOTEBOOK(notebook1), vbox6, Options_Label);

		bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
		gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
		gtk_widget_set_halign(bbox, GTK_ALIGN_END);
		xmms_box_pack_start(GTK_BOX(vbox), bbox, FALSE, 0);

		ok = gtk_button_new_with_label(_("OK"));
		g_signal_connect(ok, "clicked", G_CALLBACK(config_ok), NULL);
		xmms_box_pack_start(GTK_BOX(bbox), ok, TRUE, 0);

		cancel = gtk_button_new_with_label(_("Cancel"));
		g_signal_connect_swapped(cancel, "clicked",
					 G_CALLBACK(gtk_window_destroy),
					 mikmod_conf_window);
		xmms_box_pack_start(GTK_BOX(bbox), cancel, TRUE, 0);
		gtk_window_set_default_widget(GTK_WINDOW(mikmod_conf_window), ok);


		gtk_window_present(GTK_WINDOW(mikmod_conf_window));
	}
	else
	{
		gtk_window_present(GTK_WINDOW(mikmod_conf_window));
	}

}

static void mikmod_widget_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void config_ok(GtkWidget * widget, gpointer data)
{
	ConfigFile *cfg;
	gchar *filename;

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(Res_8)))
		mikmod_cfg.force8bit = 1;
	else
		mikmod_cfg.force8bit = 0;

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(Chan_MO)))
		mikmod_cfg.force_mono = 1;
	else
		mikmod_cfg.force_mono = 0;

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(Sample_22)))
		mikmod_cfg.mixing_freq = SAMPLE_FREQ_22;
	else if (gtk_check_button_get_active(GTK_CHECK_BUTTON(Sample_11)))
		mikmod_cfg.mixing_freq = SAMPLE_FREQ_11;
	else
		mikmod_cfg.mixing_freq = SAMPLE_FREQ_44;


	mikmod_cfg.hidden_patterns = gtk_check_button_get_active(GTK_CHECK_BUTTON(Curious_Check));
	mikmod_cfg.surround = gtk_check_button_get_active(GTK_CHECK_BUTTON(Surrond_Check));
	mikmod_cfg.volumefadeout = gtk_check_button_get_active(GTK_CHECK_BUTTON(Fadeout_Check));
	mikmod_cfg.interpolation = gtk_check_button_get_active(GTK_CHECK_BUTTON(Interp_Check));
	mikmod_cfg.filename_titles = gtk_check_button_get_active(GTK_CHECK_BUTTON(Titles_Check));

	mikmod_cfg.def_pansep = (guchar)gtk_adjustment_get_value(GTK_ADJUSTMENT(pansep_adj));
	md_pansep = mikmod_cfg.def_pansep;

	filename = xmms_user_path("config");
	cfg = xmms_cfg_open_file(filename);
	if (!cfg)
		cfg = xmms_cfg_new();

	xmms_cfg_write_int(cfg, "MIKMOD", "mixing_freq", mikmod_cfg.mixing_freq);
	xmms_cfg_write_int(cfg, "MIKMOD", "volumefadeout", mikmod_cfg.volumefadeout);
	xmms_cfg_write_int(cfg, "MIKMOD", "surround", mikmod_cfg.surround);
	xmms_cfg_write_int(cfg, "MIKMOD", "force8bit", mikmod_cfg.force8bit);
	xmms_cfg_write_int(cfg, "MIKMOD", "hidden_patterns", mikmod_cfg.hidden_patterns);
	xmms_cfg_write_int(cfg, "MIKMOD", "force_mono", mikmod_cfg.force_mono);
	xmms_cfg_write_int(cfg, "MIKMOD", "interpolation", mikmod_cfg.interpolation);
	xmms_cfg_write_int(cfg, "MIKMOD", "panning_separation", mikmod_cfg.def_pansep);

	xmms_cfg_write_file(cfg, filename);
	xmms_cfg_free(cfg);
	g_free(filename);
	gtk_window_destroy(GTK_WINDOW(mikmod_conf_window));
}

InputPlugin mikmod_ip =
{
	NULL,
	NULL,
	NULL,
	init,
	aboutbox,
	configure,
	is_our_file,
	NULL,
	play_file,
	stop,
	mod_pause,
	seek,
	NULL,
	get_time,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	get_song_info,
	NULL,
	NULL
};
