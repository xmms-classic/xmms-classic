#include <gtk/gtk.h>
#include "xmms/widget.h"
#include "xmms/util_dialog.h"
#include "xmms/playlist.h"
#include "xmms/playlist_notify.h"

PlaybackIdentity playlist_notify_playback_identity(void)
{
	return (PlaybackIdentity){ 0, 0 };
}

void playlist_set_info_identity(PlaybackIdentity identity, char *title,
				int length, int rate, int freq, int nch)
{
	(void) identity;
	(void) title;
	(void) length;
	(void) rate;
	(void) freq;
	(void) nch;
}

void playlist_notify_info_text_set_identity(PlaybackIdentity identity,
					    const gchar *text)
{
	(void) identity;
	(void) text;
}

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
