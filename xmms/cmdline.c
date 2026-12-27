/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include "main_internal.h"
#include "cmdline_actions.h"

enum
{
	OPT_SHOW_ALL_WINDOWS = 1000,
	OPT_SHOW_SKINNED_WINDOWS
};

static struct option long_options[] =
{
	{"help", 0, NULL, 'h'},
	{"session", 1, NULL, 'n'},
	{"rew", 0, NULL, 'r'},
	{"play", 0, NULL, 'p'},
	{"pause", 0, NULL, 'u'},
	{"play-pause", 0, NULL, 't'},
	{"stop", 0, NULL, 's'},
	{"fwd", 0, NULL, 'f'},
	{"enqueue", 0, NULL, 'e'},
	{"queue", 0, NULL, 'Q'},
	{"toggle-shuffle", 2, NULL, 'S'},
	{"toggle-repeat", 2, NULL, 'R'},
	{"toggle-advance", 2, NULL, 'A'},
	{"show-main-window", 0, NULL, 'm'},
	{"show-all-windows", 0, NULL, OPT_SHOW_ALL_WINDOWS},
	{"show-skinned-windows", 0, NULL, OPT_SHOW_SKINNED_WINDOWS},
	{"version", 0, NULL, 'v'},
	{"quit", 0, NULL, 'q'},
	{"sm-client-id", 1, NULL, 'i'},
	{0, 0, 0, 0}
};

void display_usage(void)
{
	fprintf(stderr, _("Usage: xmms-classic [options] [files] ...\n\n"
			  "Options:\n"
			  "--------\n"));
	fprintf(stderr, "\n  -h, --help			");
	fprintf(stderr, _("Display this text and exit."));
	fprintf(stderr, "\n  -n, --session			");
	fprintf(stderr, _("Select XMMS session (Default: 0)"));
	fprintf(stderr, "\n  -r, --rew			");
	fprintf(stderr, _("Skip backwards in playlist"));
	fprintf(stderr, "\n  -p, --play			");
	fprintf(stderr, _("Start playing current playlist"));
	fprintf(stderr, "\n  -u, --pause			");
	fprintf(stderr, _("Pause current song"));
	fprintf(stderr, "\n  -s, --stop			");
	fprintf(stderr, _("Stop current song"));
	fprintf(stderr, "\n  -t, --play-pause		");
	fprintf(stderr, _("Pause if playing, play otherwise"));
	fprintf(stderr, "\n  -f, --fwd			");
	fprintf(stderr, _("Skip forward in playlist"));
	fprintf(stderr, "\n  -e, --enqueue			");
	fprintf(stderr, _("Don't clear the playlist"));
	fprintf(stderr, "\n  -Q, --queue			");
	fprintf(stderr, _("Add file(s) to playlist and queue"));
	fprintf(stderr, "\n\n  -S, --toggle-shuffle%-10s", _("[=SWITCH]"));
	fprintf(stderr, _("Toggle the 'shuffle' flag."));
	fprintf(stderr, "\n  -R, --toggle-repeat%-11s", _("[=SWITCH]"));
	fprintf(stderr, _("Toggle the 'repeat' flag."));
	fprintf(stderr, "\n  -A, --toggle-advance%-10s", _("[=SWITCH]"));
	fprintf(stderr, _("Toggle the 'no playlist advance' flag."));
	fprintf(stderr, "\n\n  ");
	fprintf(stderr, _("SWITCH may be either 'on' or 'off'\n"));
	fprintf(stderr, "\n  -m, --show-main-window	");
	fprintf(stderr, _("Show the main window."));
	fprintf(stderr, "\n  --show-all-windows		");
	fprintf(stderr, _("Bring all XMMS Classic windows to the front."));
	fprintf(stderr, "\n  --show-skinned-windows	");
	fprintf(stderr, _("Bring the skinned windows to the front."));
	fprintf(stderr, "\n  -i, --sm-client-id		");
	fprintf(stderr, _("Previous session ID"));
	fprintf(stderr, "\n  -v, --version			");
	fprintf(stderr, _("Print version number and exit."));
	fprintf(stderr, "\n  -q, --quit			");
	fprintf(stderr, _("Close remote session."));
	fprintf(stderr, "\n\n");
	fprintf(stderr, "Report bugs to http://bugs.xmms.org\n");

	exit(0);
}

void parse_cmd_line(int argc, char **argv, struct cmdlineopt *opt)
{
	int c, i;
	char *filename;

	memset(opt, 0, sizeof(struct cmdlineopt));
	opt->session = -1;
	while ((c = getopt_long(argc, argv, "hn:rpusfeQS::R::A::mi:vtq", long_options, NULL)) != -1)
	{
		switch (c)
		{
			case 'h':
				display_usage();
				break;
			case 'n':
				opt->session = atoi(optarg);
				break;
			case 'r':
				opt->rew = TRUE;
				break;
			case 'p':
				opt->play = TRUE;
				break;
			case 'u':
				opt->pause = TRUE;
				break;
			case 's':
				opt->stop = TRUE;
				break;
			case 'f':
				opt->fwd = TRUE;
				break;
			case 't':
				opt->play_pause = TRUE;
				break;
			case 'S':
				opt->toggle_shuffle = TRUE;
				if(optarg)
					opt->shuffle = g_strdup(optarg);
				break;
			case 'R':
				opt->toggle_repeat = TRUE;
				if(optarg)
					opt->repeat = g_strdup(optarg);
				break;
				break;
			case 'A':
				opt->toggle_advance = TRUE;
				if(optarg)
					opt->advance = g_strdup(optarg);
				break;
				break;
			case 'm':
				opt->mainwin = TRUE;
				break;
			case OPT_SHOW_ALL_WINDOWS:
				opt->show_all_windows = TRUE;
				break;
			case OPT_SHOW_SKINNED_WINDOWS:
				opt->show_skinned_windows = TRUE;
				break;
			case 'e':
				opt->enqueue = TRUE;
				break;
			case 'Q':
				opt->queue = TRUE;
				break;
			case 'v':
				printf("%s %s\n", XMMS_APP_NAME, VERSION);
				exit(0);
				break;
			case 'i':
				opt->previous_session_id = g_strdup(optarg);
				break;
			case 'q':
				opt->quit = TRUE;
				break;
		}
	}
	for (i = optind; i < argc; i++)
	{
		if (argv[i][0] == '/' || strstr(argv[i], "://"))
			filename = g_strdup(argv[i]);
		else
		{
			char *tmp = g_get_current_dir();
			filename = g_strconcat(tmp, "/", argv[i], NULL);
			g_free(tmp);
		}
		opt->filenames = g_list_prepend(opt->filenames, filename);
	}
	opt->filenames = g_list_reverse(opt->filenames);
}

void handle_cmd_line_options(struct cmdlineopt *opt, gboolean remote)
{
	gboolean local = !remote && opt->session == -1;
	int i;

	if (opt->session == -1)
	{
		if (!remote)
			opt->session = ctrlsocket_get_session_id();
		else
			opt->session = 0;
	}

	if (opt->filenames != NULL)
	{
		GList *node;
		int pos = 0;

		if ((opt->enqueue && opt->play) || (opt->queue && !opt->play))
			pos = cmdline_playlist_length(local, opt->session);
		if (!opt->enqueue && !opt->queue)
			cmdline_playlist_clear(local, opt->session);
		cmdline_playlist_add(local, opt->session, opt->filenames);
		node = opt->filenames;
		while (node)
		{
			g_free(node->data);
			node = g_list_next(node);
		}
		g_list_free(opt->filenames);
		if (opt->queue && !opt->play &&
		    cmdline_playlist_length(local, opt->session) > pos) {
			for(i=pos;i<cmdline_playlist_length(local, opt->session);i++)
				cmdline_playqueue_add(local, opt->session, i);
		}
		if (opt->enqueue && opt->play &&
		    cmdline_playlist_length(local, opt->session) > pos)
			cmdline_set_playlist_pos(local, opt->session, pos);
		if (!opt->enqueue && !opt->queue)
			cmdline_play(local, opt->session);
	}
	if (opt->rew)
		cmdline_playlist_prev(local, opt->session);
	if (opt->play)
		cmdline_play(local, opt->session);
	if (opt->pause)
		cmdline_pause(local, opt->session);
	if (opt->stop)
		cmdline_stop(local, opt->session);
	if (opt->fwd)
		cmdline_playlist_next(local, opt->session);
	if (opt->play_pause)
		cmdline_play_pause(local, opt->session);
	if (opt->toggle_shuffle)
	{
		if (opt->shuffle)
		{
			if (g_strcasecmp(opt->shuffle, "on") == 0)
			{
				if (!cmdline_is_shuffle(local, opt->session))
					cmdline_toggle_shuffle(local, opt->session);
			}
			else if (g_strcasecmp(opt->shuffle, "off") == 0)
			{
				if (cmdline_is_shuffle(local, opt->session))
					cmdline_toggle_shuffle(local, opt->session);
			}
			else
				fprintf(stderr, _("Value '%s' not understood, "
						  "must be either 'on' or "
						  "'off'.\n"), opt->shuffle);
		}
		else
			cmdline_toggle_shuffle(local, opt->session);
	}
	if (opt->toggle_repeat)
	{
		if (opt->repeat)
		{
			if (g_strcasecmp(opt->repeat, "on") == 0)
			{
				if (!cmdline_is_repeat(local, opt->session))
					cmdline_toggle_repeat(local, opt->session);
			}
			else if (g_strcasecmp(opt->repeat, "off") == 0)
			{
				if (cmdline_is_repeat(local, opt->session))
					cmdline_toggle_repeat(local, opt->session);
			}
			else
				fprintf(stderr, _("Value '%s' not understood, "
						  "must be either 'on' or "
						  "'off'.\n"), opt->repeat);
		}
		else
			cmdline_toggle_repeat(local, opt->session);
	}
	if (opt->toggle_advance)
	{
		if (opt->advance)
		{
			if (g_strcasecmp(opt->advance, "on") == 0)
			{
				if (!cmdline_is_advance(local, opt->session))
					cmdline_toggle_advance(local, opt->session);
			}
			else if (g_strcasecmp(opt->advance, "off") == 0)
			{
				if (cmdline_is_advance(local, opt->session))
					cmdline_toggle_advance(local, opt->session);
			}
			else
				fprintf(stderr, _("Value '%s' not understood, must be either 'on' or 'off'.\n"), opt->advance);
		}
		else
			cmdline_toggle_advance(local, opt->session);
	}
	if (opt->mainwin)
		cmdline_main_win_toggle(local, opt->session, TRUE);
	if (opt->show_all_windows)
		cmdline_show_all_windows(local, opt->session);
	if (opt->show_skinned_windows)
		cmdline_show_skinned_windows(local, opt->session);
	if (opt->quit)
		cmdline_quit(local, opt->session);
}
