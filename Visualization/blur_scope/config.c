#include "config.h"

#include <gtk/gtk.h>

#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "blur_scope.h"
#include "xmms/i18n.h"

static GtkWidget *configure_win = NULL;
static GtkWidget *vbox, *options_frame, *options_vbox;
static GtkWidget *options_colorpicker;
static GtkWidget *bbox, *ok, *cancel;

static void configure_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void color_changed(GtkWidget *w, gpointer data)
{
	const GdkRGBA *color;

	color = gtk_color_dialog_button_get_rgba(GTK_COLOR_DIALOG_BUTTON(options_colorpicker));
	bscope_cfg.color = ((guint32)(255.0*color->red)<<16) |
		              ((guint32)(255.0*color->green)<<8) |
		              ((guint32)(255.0*color->blue));
	generate_cmap();
}

static void configure_ok(GtkWidget *w, gpointer data)
{
	gchar color[16];
	XmmsCfgChange change;

	color_changed(NULL, NULL);
	g_snprintf(color, sizeof color, "%d", (gint) bscope_cfg.color);
	change = (XmmsCfgChange){ "BlurScope", "color", color };
	xmms_cfg_apply_default_changes(&change, 1);
	gtk_window_destroy(GTK_WINDOW(configure_win));
}

static void configure_cancel(GtkWidget *w, gpointer data)
{
	bscope_cfg.color = GPOINTER_TO_UINT(data);
	generate_cmap();
	gtk_window_destroy(GTK_WINDOW(configure_win));
}

void bscope_configure (void)
{
	GdkRGBA color;
	GtkColorDialog *color_dialog;
	if(configure_win)
		return;

	bscope_read_config();
	color.red=((gdouble)(bscope_cfg.color /0x10000))/256;
	color.green=((gdouble)((bscope_cfg.color %0x10000)/0x100))/256;
	color.blue=((gdouble)((bscope_cfg.color %0x100))/256);
	color.alpha = 1.0;

	configure_win = gtk_window_new();
	gtk_widget_set_name(configure_win, "blur-scope-configure");
	gtk_window_set_title(GTK_WINDOW(configure_win), _("Color Entry"));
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

	color_dialog = gtk_color_dialog_new();
	options_colorpicker = gtk_color_dialog_button_new(color_dialog);
	gtk_widget_set_name(options_colorpicker, "blur-scope-color");
	gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(options_colorpicker), &color);
	g_signal_connect(options_colorpicker, "notify::rgba",
			 G_CALLBACK(color_changed), NULL);

	gtk_box_append(GTK_BOX(options_vbox), options_colorpicker);

	gtk_frame_set_child(GTK_FRAME(options_frame), options_vbox);

	gtk_box_append(GTK_BOX(vbox), options_frame);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	ok = gtk_button_new_with_label(_("OK"));
	gtk_widget_set_name(ok, "blur-scope-ok");
	g_signal_connect(ok, "clicked",
			   G_CALLBACK(configure_ok), NULL);
	gtk_box_append(GTK_BOX(bbox), ok);
	gtk_window_set_default_widget(GTK_WINDOW(configure_win), ok);


	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect(cancel, "clicked",
			   G_CALLBACK(configure_cancel),
			   GUINT_TO_POINTER(bscope_cfg.color));
	gtk_box_append(GTK_BOX(bbox), cancel);

	gtk_window_set_child(GTK_WINDOW(configure_win), vbox);
	gtk_window_present(GTK_WINDOW(configure_win));
}
