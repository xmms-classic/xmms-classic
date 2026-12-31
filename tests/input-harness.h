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
	int vis_time, flush_time, flushes;
	gboolean paused;
	gint capacity;
	gint polls, writes, playing_calls;
	gint busy;
	gint clock_lag_ms;
	gint fixed_output_ms;
	gint fixed_written_ms;
	gint output_failed;
	gint draining;
	gint check_vis;
	gint drain_clock;
	gint drain_step_ms;
	gint drain_time_ms;
	int volume_l, volume_r;
	gint volume_sets;
} InputCapture;

InputPlugin *input_harness_open(const char *path, InputCapture *capture);
InputPlugin *input_harness_open_host(const char *path, InputCapture *capture);
OutputPlugin *input_harness_output_plugin(void);
int input_harness_wait_end(void);
void input_harness_close(void);
void input_harness_set_format(gchar *format);

void input_harness_set_capacity(InputCapture *capture, int bytes);
void input_harness_set_busy(InputCapture *capture, gboolean busy);
void input_harness_set_lag(InputCapture *capture, int ms);
void input_harness_set_output_clock(InputCapture *capture, int ms);
void input_harness_set_written_clock(InputCapture *capture, int ms);
void input_harness_set_check_vis(InputCapture *capture, gboolean check);
void input_harness_start_drain_clock(InputCapture *capture,
				     int capacity_bytes, int step_ms);
void input_harness_wait_for(gint *value, int target, const char *event);
void input_harness_wait_flush(InputCapture *capture, int time,
			      const char *event);

GtkWidget *input_harness_file_info(const char *path);
void input_harness_wait_file_info(GtkWidget *dialog);
const gchar *input_harness_info_field(GtkWidget *dialog, const char *field);
gboolean input_harness_info_readonly(GtkWidget *dialog);
void input_harness_close_file_info(GtkWidget *dialog);

#endif
