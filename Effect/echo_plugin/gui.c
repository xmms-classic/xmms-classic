#include "xmms/i18n.h"
#include <gtk/gtk.h>
#include "libxmms/util.h"
#include "libxmms/configfile.h"
#include "echo.h"

static const char *echo_about_text =
N_("Echo Plugin\n"
   "By Johan Levin 1999.\n\n"
   "Surround echo by Carl van Schaik 1999");

static GtkWidget *conf_dialog = NULL, *surround_btn;
static GtkAdjustment *echo_delay_adj, *echo_feedback_adj, *echo_volume_adj;

static void echo_dialog_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

void echo_about(void)
{
	static GtkWidget *echo_about_dialog = NULL;

	if (echo_about_dialog != NULL)
		return;

	echo_about_dialog = xmms_show_message(_("About Echo Plugin"),
					      _(echo_about_text), _("OK"),
					      FALSE, NULL, NULL);
	g_signal_connect(echo_about_dialog, "destroy",
			 G_CALLBACK(echo_dialog_destroyed),
			 &echo_about_dialog);
}

static void apply_changes(void)
{
	gchar delay[16], feedback[16], volume[16];
	XmmsCfgChange changes[4];

	echo_delay = gtk_adjustment_get_value(echo_delay_adj);
	echo_feedback = gtk_adjustment_get_value(echo_feedback_adj);
	echo_volume = gtk_adjustment_get_value(echo_volume_adj);
	echo_surround_enable =
		gtk_check_button_get_active(GTK_CHECK_BUTTON(surround_btn));
	g_snprintf(delay, sizeof delay, "%d", echo_delay);
	g_snprintf(feedback, sizeof feedback, "%d", echo_feedback);
	g_snprintf(volume, sizeof volume, "%d", echo_volume);
	changes[0] = (XmmsCfgChange){ "echo_plugin", "delay", delay };
	changes[1] = (XmmsCfgChange){ "echo_plugin", "feedback", feedback };
	changes[2] = (XmmsCfgChange){ "echo_plugin", "volume", volume };
	changes[3] = (XmmsCfgChange){ "echo_plugin", "enable_surround",
				      echo_surround_enable ? "TRUE" : "FALSE" };
	xmms_cfg_apply_default_changes(changes, G_N_ELEMENTS(changes));
}

static void conf_ok_cb(GtkButton * button, gpointer data)
{
	apply_changes();
	gtk_window_destroy(GTK_WINDOW(conf_dialog));
}

static void conf_cancel_cb(GtkButton * button, gpointer data)
{
	gtk_window_destroy(GTK_WINDOW(conf_dialog));
}

static void conf_apply_cb(GtkButton * button, gpointer data)
{
	apply_changes();
}

void echo_configure(void)
{
	GtkWidget *button, *table, *label, *hscale;

	if (conf_dialog != NULL)
		return;

	conf_dialog = gtk_dialog_new();
	gtk_widget_set_name(conf_dialog, "echo-configure");
	g_signal_connect(conf_dialog, "destroy",
			 G_CALLBACK(echo_dialog_destroyed), &conf_dialog);
	gtk_window_set_title(GTK_WINDOW(conf_dialog), _("Configure Echo"));

	echo_delay_adj = gtk_adjustment_new(echo_delay, 0, MAX_DELAY + 100, 10, 100, 100);
	echo_feedback_adj = gtk_adjustment_new(echo_feedback, 0, 100 + 10, 2, 10, 10);
	echo_volume_adj = gtk_adjustment_new(echo_volume, 0, 100 + 10, 2, 10, 10);

	table = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(table), 5);
	gtk_widget_set_margin_start(table, 5);
	gtk_widget_set_margin_end(table, 5);
	gtk_widget_set_margin_top(table, 5);
	gtk_widget_set_margin_bottom(table, 5);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(conf_dialog))),
		       table);

	label = gtk_label_new(_("Delay: (ms)"));
	gtk_label_set_xalign(GTK_LABEL(label), 1.0);
	gtk_grid_attach(GTK_GRID(table), label, 0, 0, 1, 1);

	label = gtk_label_new(_("Feedback: (%)"));
	gtk_label_set_xalign(GTK_LABEL(label), 1.0);
	gtk_grid_attach(GTK_GRID(table), label, 0, 1, 1, 1);

	label = gtk_label_new(_("Volume: (%)"));
	gtk_label_set_xalign(GTK_LABEL(label), 1.0);
	gtk_grid_attach(GTK_GRID(table), label, 0, 2, 1, 1);

	hscale = gtk_scale_new(GTK_ORIENTATION_HORIZONTAL, echo_delay_adj);
	gtk_widget_set_name(hscale, "echo-delay");
	gtk_widget_set_size_request(hscale, 400, 35);
	gtk_scale_set_digits(GTK_SCALE(hscale), 0);
	gtk_grid_attach(GTK_GRID(table), hscale, 1, 0, 1, 1);

	hscale = gtk_scale_new(GTK_ORIENTATION_HORIZONTAL, echo_feedback_adj);
	gtk_widget_set_name(hscale, "echo-feedback");
	gtk_widget_set_size_request(hscale, 400, 35);
	gtk_scale_set_digits(GTK_SCALE(hscale), 0);
	gtk_grid_attach(GTK_GRID(table), hscale, 1, 1, 1, 1);

	hscale = gtk_scale_new(GTK_ORIENTATION_HORIZONTAL, echo_volume_adj);
	gtk_widget_set_name(hscale, "echo-volume");
	gtk_widget_set_size_request(hscale, 400, 35);
	gtk_scale_set_digits(GTK_SCALE(hscale), 0);
	gtk_grid_attach(GTK_GRID(table), hscale, 1, 2, 1, 1);

	surround_btn = gtk_check_button_new_with_label(_("Surround echo"));
	gtk_widget_set_name(surround_btn, "echo-surround");
	gtk_check_button_set_active(GTK_CHECK_BUTTON(surround_btn),
				     echo_surround_enable);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(conf_dialog))),
		       surround_btn);

	button = gtk_dialog_add_button(GTK_DIALOG(conf_dialog), _("OK"),
				       GTK_RESPONSE_OK);
	gtk_widget_set_name(button, "echo-ok");
	g_signal_connect(button, "clicked", G_CALLBACK(conf_ok_cb), NULL);
	gtk_window_set_default_widget(GTK_WINDOW(conf_dialog), button);

	button = gtk_dialog_add_button(GTK_DIALOG(conf_dialog), _("Cancel"),
				       GTK_RESPONSE_CANCEL);
	g_signal_connect(button, "clicked", G_CALLBACK(conf_cancel_cb), NULL);

	button = gtk_dialog_add_button(GTK_DIALOG(conf_dialog), _("Apply"),
				       GTK_RESPONSE_APPLY);
	gtk_widget_set_name(button, "echo-apply");
	g_signal_connect(button, "clicked", G_CALLBACK(conf_apply_cb), NULL);

	gtk_window_present(GTK_WINDOW(conf_dialog));
}
