#include "config.h"

#include <gtk/gtk.h>

#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "opengl_spectrum.h"

#include "xmms/i18n.h"

static GtkWidget *configure_win = NULL;
static GtkWidget *vbox, *options_frame, *options_vbox;
static GtkWidget *options_3dfx_fullscreen;
static GtkWidget *bbox, *ok, *cancel;

static void configure_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void configure_ok(GtkWidget *w, gpointer data)
{
	ConfigFile *cfg;
	gchar *filename;

	oglspectrum_cfg.tdfx_mode = gtk_check_button_get_active(GTK_CHECK_BUTTON(options_3dfx_fullscreen));

	filename = xmms_user_path("config");
	cfg = xmms_cfg_open_file(filename);
	if (!cfg)
		cfg = xmms_cfg_new();
	xmms_cfg_write_boolean(cfg, "OpenGL Spectrum", "tdfx_fullscreen", oglspectrum_cfg.tdfx_mode);
	xmms_cfg_write_file(cfg, filename);
	xmms_cfg_free(cfg);
	g_free(filename);

	gtk_window_destroy(GTK_WINDOW(configure_win));
}

void oglspectrum_configure (void)
{
	if(configure_win)
		return;

	oglspectrum_read_config();

	configure_win = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(configure_win), _("OpenGL Spectrum configuration"));
	gtk_window_set_resizable(GTK_WINDOW(configure_win), FALSE);
	g_signal_connect(configure_win, "destroy",
			 G_CALLBACK(configure_destroyed), &configure_win);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);

	options_frame = gtk_frame_new(_("Options:"));
	gtk_widget_set_margin_start(options_frame, 5);
	gtk_widget_set_margin_end(options_frame, 5);
	gtk_widget_set_margin_top(options_frame, 5);
	gtk_widget_set_margin_bottom(options_frame, 5);

	options_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(options_vbox, 5);
	gtk_widget_set_margin_end(options_vbox, 5);
	gtk_widget_set_margin_top(options_vbox, 5);
	gtk_widget_set_margin_bottom(options_vbox, 5);

	options_3dfx_fullscreen = gtk_check_button_new_with_label(_("3DFX Fullscreen mode"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(options_3dfx_fullscreen), oglspectrum_cfg.tdfx_mode);
	gtk_box_append(GTK_BOX(options_vbox), options_3dfx_fullscreen);

	gtk_frame_set_child(GTK_FRAME(options_frame), options_vbox);

	gtk_box_append(GTK_BOX(vbox), options_frame);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(configure_ok), NULL);
	gtk_box_append(GTK_BOX(bbox), ok);


	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), configure_win);
	gtk_box_append(GTK_BOX(bbox), cancel);

	gtk_window_set_child(GTK_WINDOW(configure_win), vbox);
	gtk_window_set_default_widget(GTK_WINDOW(configure_win), ok);
	gtk_window_present(GTK_WINDOW(configure_win));
}
