#include "prefs_font.h"

#include "bitmapfont.h"
#include "i18n.h"

static void font_list_response(GtkDialog *dialog, gint response, gpointer data)
{
	GtkEntry *entry = data;

	if (response == GTK_RESPONSE_OK)
	{
		GtkListBox *list;
		GtkListBoxRow *row;

		list = g_object_get_data(G_OBJECT(dialog), "bitmap-font-list");
		row = gtk_list_box_get_selected_row(list);
		if (row)
		{
			GtkLabel *label = GTK_LABEL(
				gtk_list_box_row_get_child(row));

			gtk_editable_set_text(GTK_EDITABLE(entry),
					      gtk_label_get_text(label));
		}
	}
	gtk_window_destroy(GTK_WINDOW(dialog));
}

void prefs_font_browse_dialog(const gchar *title, GtkEntry *entry)
{
	GtkWidget *dialog, *scroller, *list;
	GList *fonts, *node;
	gint index = 0;
	gint current_row = -1;

	dialog = gtk_dialog_new_with_buttons(title, NULL,
					     GTK_DIALOG_MODAL |
					     GTK_DIALOG_DESTROY_WITH_PARENT,
					     _("_Cancel"), GTK_RESPONSE_CANCEL,
					     _("_OK"), GTK_RESPONSE_OK,
					     NULL);
	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list),
					GTK_SELECTION_SINGLE);
	fonts = bitmap_font_list();
	for (node = fonts; node; node = node->next)
	{
		GtkWidget *row = gtk_label_new((gchar *) node->data);

		gtk_label_set_xalign(GTK_LABEL(row), 0.0);
		gtk_list_box_append(GTK_LIST_BOX(list), row);
		if (g_ascii_strcasecmp((gchar *) node->data,
				       gtk_editable_get_text(GTK_EDITABLE(entry))) == 0)
			current_row = index;
		index++;
	}
	g_list_free_full(fonts, g_free);
	if (current_row >= 0)
		gtk_list_box_select_row(GTK_LIST_BOX(list),
					gtk_list_box_get_row_at_index(
						GTK_LIST_BOX(list),
						current_row));

	scroller = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	gtk_widget_set_size_request(scroller, 420, 300);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(
				GTK_DIALOG(dialog))), scroller);

	g_object_set_data(G_OBJECT(dialog), "bitmap-font-list", list);
	g_signal_connect(dialog, "response",
			 G_CALLBACK(font_list_response), entry);
	gtk_widget_show(dialog);
}
