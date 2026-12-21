#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <gtk/gtk.h>

#ifdef HAVE_SCHED_H
#include <sched.h>
#endif

#ifdef HAVE_NANOSLEEP
# include <time.h>
#elif TIME_WITH_SYS_TIME
# include <sys/time.h>
# include <time.h>
#else
# if HAVE_SYS_TIME_H
#  include <sys/time.h>
# else
#  include <time.h>
# endif
#endif

#ifndef HAVE_NANOSLEEP
# include <sys/types.h>
# ifdef HAVE_UNISTD_H
#  include <unistd.h>
# endif
#endif


static void xmms_show_message_response(GtkDialog *dialog, gint response_id, gpointer data)
{
	gtk_window_destroy(GTK_WINDOW(dialog));
}

GtkWidget *xmms_show_message(gchar * title, gchar * text, gchar * button_text, gboolean modal, GCallback button_action, gpointer action_data)
{
	GtkWidget *dialog, *box, *label, *button;

	dialog = gtk_dialog_new();
	gtk_window_set_title(GTK_WINDOW(dialog), title);
	gtk_window_set_modal(GTK_WINDOW(dialog), modal);

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_margin_start(box, 15);
	gtk_widget_set_margin_end(box, 15);
	gtk_widget_set_margin_top(box, 15);
	gtk_widget_set_margin_bottom(box, 15);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))),
		       box);

	label = gtk_label_new(text);
	gtk_box_append(GTK_BOX(box), label);

	button = gtk_dialog_add_button(GTK_DIALOG(dialog), button_text,
				       GTK_RESPONSE_OK);
	if (button_action)
		g_signal_connect(button, "clicked", button_action, action_data);
	g_signal_connect(dialog, "response",
			 G_CALLBACK(xmms_show_message_response), NULL);

	gtk_window_set_default_widget(GTK_WINDOW(dialog), button);

	gtk_window_present(GTK_WINDOW(dialog));

	return dialog;
}

gboolean xmms_check_realtime_priority(void)
{
#if defined(HAVE_SCHED_H) && defined(HAVE_SCHED_SETSCHEDULER)
	return sched_getscheduler(0) == SCHED_RR;
#else
	return FALSE;
#endif
}

void xmms_usleep(gint usec)
{
#ifdef HAVE_NANOSLEEP
	struct timespec req;

	req.tv_sec = usec / 1000000;
	usec -= req.tv_sec * 1000000;
	req.tv_nsec = usec * 1000;

	nanosleep(&req, NULL);
#else
	struct timeval tv;

	tv.tv_sec = usec / 1000000;
	usec -= tv.tv_sec * 1000000;
	tv.tv_usec = usec;
	select(0, NULL, NULL, NULL, &tv);
#endif
}
