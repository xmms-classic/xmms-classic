#ifndef XMMS_INPUT_HARNESS_H
#define XMMS_INPUT_HARNESS_H

#include <gtk/gtk.h>
#include "xmms/plugin.h"

/* Run one module at a time. Read the capture after stop joins the decoder. */
typedef struct
{
	AFormat format;
	int rate, channels, opens, closes;
	GThread *caller;
	gboolean opened_on_caller, informed_on_caller;
	int info_calls;
	gboolean fail_open;
	gchar *title;
	int length, bitrate, frequency, info_channels;
	GByteArray *pcm, *vis;
	int vis_time, flush_time;
	gboolean paused;
} InputCapture;

InputPlugin *input_harness_open(const char *path, InputCapture *capture);
int input_harness_wait_end(void);
void input_harness_close(void);
void input_harness_set_format(gchar *format);

GtkWidget *input_harness_file_info(const char *path);
const gchar *input_harness_info_field(GtkWidget *dialog, const char *field);
gboolean input_harness_info_readonly(GtkWidget *dialog);
void input_harness_close_file_info(GtkWidget *dialog);

#endif
