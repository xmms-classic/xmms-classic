#include "config.h"

#include "xmms/i18n.h"
#include <gtk/gtk.h>

#include <signal.h>
#include <string.h>

#include "xmms/plugin.h"
#include "libxmms/configfile.h"
#include "song_change_core.h"

static void init(void);
static void cleanup(void);
static void configure(void);

static SongChangeActions *actions = NULL;
static char *cmd_line = NULL;
static char *cmd_line_after = NULL;
static char *cmd_line_end = NULL;

static GtkWidget *configure_win = NULL, *configure_vbox;
static GtkWidget *cmd_entry, *cmd_after_entry, *cmd_end_entry;

GeneralPlugin sc_gp =
{
	NULL,
	NULL,
	-1,
	NULL,
	init,
	NULL,
	configure,
	cleanup,
};

GeneralPlugin *get_gplugin_info(void)
{
	sc_gp.description = g_strdup_printf(_("Song Change %s"), VERSION);
	return &sc_gp;
}

static void read_config(void)
{
	ConfigFile *cfgfile;

	g_free(cmd_line);
	g_free(cmd_line_after);
	g_free(cmd_line_end);
	cmd_line = NULL;
	cmd_line_after = NULL;
	cmd_line_end = NULL;

	if ((cfgfile = xmms_cfg_open_default_file()) != NULL)
	{
		xmms_cfg_read_string(cfgfile, "song_change", "cmd_line", &cmd_line);
		xmms_cfg_read_string(cfgfile, "song_change", "cmd_line_after", &cmd_line_after);
		xmms_cfg_read_string(cfgfile, "song_change", "cmd_line_end", &cmd_line_end);
		xmms_cfg_free(cfgfile);
	}
	if (!cmd_line)
		cmd_line = g_strdup("");
	if (!cmd_line_after)
		cmd_line_after = g_strdup("");
	if (!cmd_line_end)
		cmd_line_end = g_strdup("");
}

static void init(void)
{
	read_config();
	actions = song_change_actions_new();
	song_change_actions_set_commands(actions, cmd_line, cmd_line_after,
					 cmd_line_end);
	song_change_actions_start(actions);
}

static void cleanup(void)
{
	if (actions)
	{
		song_change_actions_stop(actions);
		song_change_actions_free(actions);
		actions = NULL;
	}
	g_free(cmd_line);
	g_free(cmd_line_after);
	g_free(cmd_line_end);
	cmd_line = NULL;
	cmd_line_after = NULL;
	cmd_line_end = NULL;
	signal(SIGCHLD, SIG_DFL);
}

static void configure_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void save_and_close(GtkWidget *w, gpointer data)
{
	char *cmd, *cmd_after, *cmd_end;
	ConfigFile *cfgfile = xmms_cfg_open_default_file();

	cmd = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_entry));
	cmd_after = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_after_entry));
	cmd_end = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_end_entry));

	xmms_cfg_write_string(cfgfile, "song_change", "cmd_line", cmd);
	xmms_cfg_write_string(cfgfile, "song_change", "cmd_line_after", cmd_after);
	xmms_cfg_write_string(cfgfile, "song_change", "cmd_line_end", cmd_end);
	xmms_cfg_write_default_file(cfgfile);
	xmms_cfg_free(cfgfile);

	if (actions)
	{
		g_free(cmd_line);
		cmd_line = g_strdup(cmd);
		g_free(cmd_line_after);
		cmd_line_after = g_strdup(cmd_after);
		g_free(cmd_line_end);
		cmd_line_end = g_strdup(cmd_end);
		song_change_actions_set_commands(actions, cmd_line,
						 cmd_line_after,
						 cmd_line_end);
	}
	gtk_window_destroy(GTK_WINDOW(configure_win));
}

static void warn_user(void)
{
	GtkWidget *warn_win, *warn_vbox, *warn_desc;
	GtkWidget *warn_bbox, *warn_yes, *warn_no;

	warn_win = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(warn_win), _("Warning"));
	gtk_window_set_transient_for(GTK_WINDOW(warn_win),
				     GTK_WINDOW(configure_win));
	gtk_window_set_modal(GTK_WINDOW(warn_win), TRUE);


	warn_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(warn_vbox, 10);
	gtk_widget_set_margin_end(warn_vbox, 10);
	gtk_widget_set_margin_top(warn_vbox, 10);
	gtk_widget_set_margin_bottom(warn_vbox, 10);
	gtk_window_set_child(GTK_WINDOW(warn_win), warn_vbox);

	warn_desc = gtk_label_new(_(
		"Filename and song title tags should be inside "
		"double quotes (\").  Not doing so might be a "
		"security risk.  Continue anyway?"));
	gtk_label_set_justify(GTK_LABEL(warn_desc), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(warn_desc), 0.0);
	gtk_box_append(GTK_BOX(warn_vbox), warn_desc);
	gtk_label_set_wrap(GTK_LABEL(warn_desc), TRUE);

	warn_bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(warn_bbox), TRUE);
	gtk_widget_set_halign(warn_bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(warn_vbox), warn_bbox);

	warn_yes = gtk_button_new_with_label(_("Yes"));
	g_signal_connect(warn_yes, "clicked",
			 G_CALLBACK(save_and_close), NULL);
	g_signal_connect_swapped(warn_yes, "clicked",
				 G_CALLBACK(gtk_window_destroy), warn_win);
	gtk_box_append(GTK_BOX(warn_bbox), warn_yes);
	gtk_window_set_default_widget(GTK_WINDOW(warn_win), warn_yes);

	warn_no = gtk_button_new_with_label(_("No"));
	g_signal_connect_swapped(warn_no, "clicked",
				 G_CALLBACK(gtk_window_destroy), warn_win);
	gtk_box_append(GTK_BOX(warn_bbox), warn_no);

	gtk_window_present(GTK_WINDOW(warn_win));
}

static int check_command(char *command)
{
	const char *dangerous = "fns";
	char *c;
	int qu = 0;

	for (c = command; *c != '\0'; c++)
	{
		if (*c == '"' && (c == command || *(c - 1) != '\\'))
			qu = !qu;
		else if (*c == '%' && !qu && strchr(dangerous, *(c + 1)))
			return -1;
	}
	return 0;
}

static void configure_ok_cb(GtkWidget *w, gpointer data)
{
	char *cmd, *cmd_after, *cmd_end;

	cmd = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_entry));
	cmd_after = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_after_entry));
	cmd_end = (char *) gtk_editable_get_text(GTK_EDITABLE(cmd_end_entry));

	if (check_command(cmd) < 0 || check_command(cmd_after) < 0
	                           || check_command(cmd_end) < 0)
		warn_user();
	else
		save_and_close(NULL, NULL);
}


static void configure(void)
{
	GtkWidget *sep1, *sep2, *sep3;
	GtkWidget *cmd_hbox, *cmd_label;
	GtkWidget *cmd_after_hbox, *cmd_after_label;
	GtkWidget *cmd_end_hbox, *cmd_end_label;
	GtkWidget *cmd_desc, *cmd_after_desc, *cmd_end_desc, *f_desc;
	GtkWidget *configure_bbox, *configure_ok, *configure_cancel;
	GtkWidget *song_frame, *song_vbox;
	char *temp;

	if (configure_win)
		return;

	read_config();

	configure_win = gtk_window_new();
	g_signal_connect(configure_win, "destroy",
			 G_CALLBACK(configure_destroyed), &configure_win);
	gtk_window_set_title(GTK_WINDOW(configure_win),
			     _("Song Change Configuration"));


	configure_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(configure_vbox, 10);
	gtk_widget_set_margin_end(configure_vbox, 10);
	gtk_widget_set_margin_top(configure_vbox, 10);
	gtk_widget_set_margin_bottom(configure_vbox, 10);
	gtk_window_set_child(GTK_WINDOW(configure_win), configure_vbox);

	song_frame = gtk_frame_new(_("Commands"));
	gtk_box_append(GTK_BOX(configure_vbox), song_frame);
	song_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(song_vbox, 5);
	gtk_widget_set_margin_end(song_vbox, 5);
	gtk_widget_set_margin_top(song_vbox, 5);
	gtk_widget_set_margin_bottom(song_vbox, 5);
	gtk_frame_set_child(GTK_FRAME(song_frame), song_vbox);

	cmd_desc = gtk_label_new(_(
		   "Shell-command to run when xmms starts a new song."));
	gtk_label_set_justify(GTK_LABEL(cmd_desc), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(cmd_desc), 0.0);
	gtk_box_append(GTK_BOX(song_vbox), cmd_desc);
	gtk_label_set_wrap(GTK_LABEL(cmd_desc), TRUE);

	cmd_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(song_vbox), cmd_hbox);

	cmd_label = gtk_label_new(_("Command:"));
	gtk_box_append(GTK_BOX(cmd_hbox), cmd_label);

	cmd_entry = gtk_entry_new();
	if (cmd_line)
		gtk_editable_set_text(GTK_EDITABLE(cmd_entry), cmd_line);
	gtk_widget_set_size_request(cmd_entry, 200, -1);
	gtk_box_append(GTK_BOX(cmd_hbox), cmd_entry);
	gtk_widget_set_hexpand(cmd_entry, TRUE);

	sep1 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(song_vbox), sep1);
	gtk_widget_set_vexpand(sep1, TRUE);


	cmd_after_desc = gtk_label_new(_(
		   "Shell-command to run toward the end of a song."));
	gtk_label_set_justify(GTK_LABEL(cmd_after_desc), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(cmd_after_desc), 0.0);
	gtk_box_append(GTK_BOX(song_vbox), cmd_after_desc);
	gtk_label_set_wrap(GTK_LABEL(cmd_after_desc), TRUE);

	cmd_after_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(song_vbox), cmd_after_hbox);

	cmd_after_label = gtk_label_new(_("Command:"));
	gtk_box_append(GTK_BOX(cmd_after_hbox), cmd_after_label);

	cmd_after_entry = gtk_entry_new();
	if (cmd_line_after)
		gtk_editable_set_text(GTK_EDITABLE(cmd_after_entry), cmd_line_after);
	gtk_widget_set_size_request(cmd_after_entry, 200, -1);
	gtk_box_append(GTK_BOX(cmd_after_hbox), cmd_after_entry);
	gtk_widget_set_hexpand(cmd_after_entry, TRUE);
	sep2 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(song_vbox), sep2);
	gtk_widget_set_vexpand(sep2, TRUE);


	cmd_end_desc = gtk_label_new(_(
		"Shell-command to run when xmms reaches the end "
		"of the playlist."));
	gtk_label_set_justify(GTK_LABEL(cmd_end_desc), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(cmd_end_desc), 0.0);
	gtk_box_append(GTK_BOX(song_vbox), cmd_end_desc);
	gtk_label_set_wrap(GTK_LABEL(cmd_end_desc), TRUE);

	cmd_end_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(song_vbox), cmd_end_hbox);

	cmd_end_label = gtk_label_new(_("Command:"));
	gtk_box_append(GTK_BOX(cmd_end_hbox), cmd_end_label);

	cmd_end_entry = gtk_entry_new();
	if (cmd_line_end)
		gtk_editable_set_text(GTK_EDITABLE(cmd_end_entry), cmd_line_end);
	gtk_widget_set_size_request(cmd_end_entry, 200, -1);
	gtk_box_append(GTK_BOX(cmd_end_hbox), cmd_end_entry);
	gtk_widget_set_hexpand(cmd_end_entry, TRUE);
	sep3 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(song_vbox), sep3);
	gtk_widget_set_vexpand(sep3, TRUE);


	temp = g_strdup_printf(
		_("You can use the following format strings which "
		  "will be substituted before calling the command "
		  "(not all are useful for the end-of-playlist command).\n\n"
		  "%%F: Frequency (in hertz)\n"
		  "%%c: Number of channels\n"
		  "%%f: filename (full path)\n"
		  "%%l: length (in milliseconds)\n"
		  "%%n or %%s: Song name\n"
		  "%%r: Rate (in bits per second)\n"
		  "%%t: Playlist position (%%02d)\n"
		  "%%p: Currently playing (1 or 0)"));
	f_desc = gtk_label_new(temp);
	g_free(temp);

	gtk_label_set_justify(GTK_LABEL(f_desc), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(f_desc), 0.0);
	gtk_box_append(GTK_BOX(song_vbox), f_desc);
	gtk_label_set_wrap(GTK_LABEL(f_desc), TRUE);


	configure_bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(configure_bbox), TRUE);
	gtk_widget_set_halign(configure_bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(configure_vbox), configure_bbox);

	configure_ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(configure_ok, "clicked", G_CALLBACK(configure_ok_cb), NULL);
	gtk_box_append(GTK_BOX(configure_bbox), configure_ok);
	gtk_window_set_default_widget(GTK_WINDOW(configure_win), configure_ok);

	configure_cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(configure_cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), configure_win);
	gtk_box_append(GTK_BOX(configure_bbox), configure_cancel);

	gtk_window_present(GTK_WINDOW(configure_win));
}
