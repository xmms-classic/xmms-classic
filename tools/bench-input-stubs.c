#include <gtk/gtk.h>
#include "xmms/widget.h"
#include "xmms/util_dialog.h"

gboolean util_dialog_keypress_cb(GtkWidget *widget, WidgetEvent *event,
				 gpointer data)
{
	(void) widget;
	(void) event;
	(void) data;
	return FALSE;
}

void widget_connect_key(GtkWidget *widget, WidgetEventReturnCb callback,
			gpointer data)
{
	(void) widget;
	(void) callback;
	(void) data;
}
