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

#define MW_ROOT(mnu) \
	{ .row = MAINWIN_MENU_ROW_ROOT, .menu = (mnu) }
#define MW_SECTION \
	{ .row = MAINWIN_MENU_ROW_SECTION }
#define MW_SUBMENU(lbl) \
	{ .row = MAINWIN_MENU_ROW_SUBMENU, .label = N_(lbl) }
#define MW_SUBMENU_REF(lbl, mnu) \
	{ .row = MAINWIN_MENU_ROW_SUBMENU_REF, .label = N_(lbl), \
	  .submenu = (mnu) }
#define MW_END \
	{ .row = MAINWIN_MENU_ROW_END }
#define MW_PLAIN(lbl, aid, mnu, itm, key) \
	{ .row = MAINWIN_MENU_ROW_ITEM, .kind = MAINWIN_MENU_KIND_PLAIN, \
	  .label = N_(lbl), .id = (aid), .menu = (mnu), .item = (itm), \
	  .accel = (key) }
#define MW_TOGGLE(lbl, aid, mnu, itm, key, cfgfield) \
	{ .row = MAINWIN_MENU_ROW_ITEM, .kind = MAINWIN_MENU_KIND_TOGGLE, \
	  .label = N_(lbl), .id = (aid), .menu = (mnu), .item = (itm), \
	  .accel = (key), .value = (cfgfield) }
#define MW_RADIO(lbl, aid, mnu, itm, key, cfgfield, bse) \
	{ .row = MAINWIN_MENU_ROW_ITEM, .kind = MAINWIN_MENU_KIND_RADIO, \
	  .label = N_(lbl), .id = (aid), .menu = (mnu), .item = (itm), \
	  .accel = (key), .value = (cfgfield), .base = (bse) }

static const MainwinMenuEntry mainwin_menu_entries[] =
{
	MW_ROOT(MAINWIN_MENU_OPTIONS),
	MW_PLAIN("Preferences", "opt-prefs", MAINWIN_MENU_OPTIONS,
		 MAINWIN_OPT_PREFS, "<Control>P"),
	MW_PLAIN("Skin Browser", "opt-skin", MAINWIN_MENU_OPTIONS,
		 MAINWIN_OPT_SKIN, "<Alt>S"),
	MW_PLAIN("Reload skin", "opt-reload-skin", MAINWIN_MENU_OPTIONS,
		 MAINWIN_OPT_RELOADSKIN, "F5"),
	MW_SECTION,
	MW_TOGGLE("Repeat", "opt-repeat", MAINWIN_MENU_OPTIONS,
		  MAINWIN_OPT_REPEAT, "R", &cfg.repeat),
	MW_TOGGLE("Shuffle", "opt-shuffle", MAINWIN_MENU_OPTIONS,
		  MAINWIN_OPT_SHUFFLE, "S", &cfg.shuffle),
	MW_TOGGLE("No Playlist Advance", "opt-npa", MAINWIN_MENU_OPTIONS,
		  MAINWIN_OPT_NPA, "<Control>N", &cfg.no_playlist_advance),
	MW_SECTION,
	MW_RADIO("Time Elapsed", "opt-timer", MAINWIN_MENU_OPTIONS,
		 MAINWIN_OPT_TELAPSED, "<Control>E", &cfg.timer_mode,
		 MAINWIN_OPT_TELAPSED),
	MW_RADIO("Time Remaining", "opt-timer", MAINWIN_MENU_OPTIONS,
		 MAINWIN_OPT_TREMAINING, "<Control>R", &cfg.timer_mode,
		 MAINWIN_OPT_TELAPSED),
	MW_TOGGLE("Time Display (MMM:SS)", "opt-timer-display",
		  MAINWIN_MENU_OPTIONS, MAINWIN_OPT_TDISPLAY,
		  "<Shift><Control>L", &cfg.timer_minutes_only),
	MW_SECTION,
	MW_TOGGLE("Always On Top", "opt-always-on-top", MAINWIN_MENU_OPTIONS,
		  MAINWIN_OPT_ALWAYS, "<Control>A", &cfg.always_on_top),
	MW_TOGGLE("Show on all desktops", "opt-sticky", MAINWIN_MENU_OPTIONS,
		  MAINWIN_OPT_STICKY, "<Control>S", &cfg.sticky),
	MW_SUBMENU("WindowShade"),
	MW_TOGGLE("WindowShade Mode", "opt-main-shade", MAINWIN_MENU_OPTIONS,
		  MAINWIN_OPT_WS, "<Control>W", &cfg.player_shaded),
	MW_TOGGLE("Playlist WindowShade Mode", "opt-playlist-shade",
		  MAINWIN_MENU_OPTIONS, MAINWIN_OPT_PWS,
		  "<Control><Shift>W", &cfg.playlist_shaded),
	MW_TOGGLE("Equalizer WindowShade Mode", "opt-eq-shade",
		  MAINWIN_MENU_OPTIONS, MAINWIN_OPT_EQWS,
		  "<Control><Alt>W", &cfg.equalizer_shaded),
	MW_END,
	MW_SECTION,
	MW_TOGGLE("Double size", "opt-double-size", MAINWIN_MENU_OPTIONS,
		  MAINWIN_OPT_DOUBLESIZE, "<Control>D", &cfg.skin_enlarge),
	MW_TOGGLE("Easy Move", "opt-easy-move", MAINWIN_MENU_OPTIONS,
		  MAINWIN_OPT_EASY_MOVE, NULL, &cfg.easy_move),
	MW_END,

	MW_ROOT(MAINWIN_MENU_SONGNAME),
	MW_PLAIN("File Info", "song-file-info", MAINWIN_MENU_SONGNAME,
		 MAINWIN_SONGNAME_FILEINFO, NULL),
	MW_PLAIN("Jump To File", "song-jump-to-file", MAINWIN_MENU_SONGNAME,
		 MAINWIN_SONGNAME_JTF, NULL),
	MW_PLAIN("Jump To Time", "song-jump-to-time", MAINWIN_MENU_SONGNAME,
		 MAINWIN_SONGNAME_JTT, NULL),
	MW_TOGGLE("Autoscroll Song Name", "song-autoscroll",
		  MAINWIN_MENU_SONGNAME, MAINWIN_SONGNAME_SCROLL, NULL,
		  &cfg.autoscroll),
	MW_END,

	MW_ROOT(MAINWIN_MENU_VIS),
	MW_SUBMENU("Visualization Mode"),
	MW_RADIO("Analyzer", "vis-mode", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_ANALYZER, NULL, &cfg.vis_type,
		 MAINWIN_VIS_ANALYZER),
	MW_RADIO("Scope", "vis-mode", MAINWIN_MENU_VIS, MAINWIN_VIS_SCOPE,
		 NULL, &cfg.vis_type, MAINWIN_VIS_ANALYZER),
	MW_RADIO("Off", "vis-mode", MAINWIN_MENU_VIS, MAINWIN_VIS_OFF,
		 NULL, &cfg.vis_type, MAINWIN_VIS_ANALYZER),
	MW_END,
	MW_SUBMENU("Analyzer Mode"),
	MW_SECTION,
	MW_RADIO("Normal", "vis-analyzer-mode", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_ANALYZER_NORMAL, NULL, &cfg.analyzer_mode,
		 MAINWIN_VIS_ANALYZER_NORMAL),
	MW_RADIO("Fire", "vis-analyzer-mode", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_ANALYZER_FIRE, NULL, &cfg.analyzer_mode,
		 MAINWIN_VIS_ANALYZER_NORMAL),
	MW_RADIO("Vertical Lines", "vis-analyzer-mode", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_ANALYZER_VLINES, NULL, &cfg.analyzer_mode,
		 MAINWIN_VIS_ANALYZER_NORMAL),
	MW_SECTION,
	MW_RADIO("Lines", "vis-analyzer-type", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_ANALYZER_LINES, NULL, &cfg.analyzer_type,
		 MAINWIN_VIS_ANALYZER_LINES),
	MW_RADIO("Bars", "vis-analyzer-type", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_ANALYZER_BARS, NULL, &cfg.analyzer_type,
		 MAINWIN_VIS_ANALYZER_LINES),
	MW_SECTION,
	MW_TOGGLE("Peaks", "vis-analyzer-peaks", MAINWIN_MENU_VIS,
		  MAINWIN_VIS_ANALYZER_PEAKS, NULL, &cfg.analyzer_peaks),
	MW_END,
	MW_SUBMENU("Scope Mode"),
	MW_RADIO("Dot Scope", "vis-scope-mode", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_SCOPE_DOT, NULL, &cfg.scope_mode,
		 MAINWIN_VIS_SCOPE_DOT),
	MW_RADIO("Line Scope", "vis-scope-mode", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_SCOPE_LINE, NULL, &cfg.scope_mode,
		 MAINWIN_VIS_SCOPE_DOT),
	MW_RADIO("Solid Scope", "vis-scope-mode", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_SCOPE_SOLID, NULL, &cfg.scope_mode,
		 MAINWIN_VIS_SCOPE_DOT),
	MW_END,
	MW_SUBMENU("WindowShade VU Mode"),
	MW_RADIO("Normal", "vis-vu-mode", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_VU_NORMAL, NULL, &cfg.vu_mode,
		 MAINWIN_VIS_VU_NORMAL),
	MW_RADIO("Smooth", "vis-vu-mode", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_VU_SMOOTH, NULL, &cfg.vu_mode,
		 MAINWIN_VIS_VU_NORMAL),
	MW_END,
	MW_SUBMENU("Refresh Rate"),
	MW_RADIO("Full (~50 fps)", "vis-refresh", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_REFRESH_FULL, NULL, &cfg.vis_refresh,
		 MAINWIN_VIS_REFRESH_FULL),
	MW_RADIO("Half (~25 fps)", "vis-refresh", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_REFRESH_HALF, NULL, &cfg.vis_refresh,
		 MAINWIN_VIS_REFRESH_FULL),
	MW_RADIO("Quarter (~13 fps)", "vis-refresh", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_REFRESH_QUARTER, NULL, &cfg.vis_refresh,
		 MAINWIN_VIS_REFRESH_FULL),
	MW_RADIO("Eighth (~6 fps)", "vis-refresh", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_REFRESH_EIGHTH, NULL, &cfg.vis_refresh,
		 MAINWIN_VIS_REFRESH_FULL),
	MW_END,
	MW_SUBMENU("Analyzer Falloff"),
	MW_RADIO("Slowest", "vis-afalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_AFALLOFF_SLOWEST, NULL, &cfg.analyzer_falloff,
		 MAINWIN_VIS_AFALLOFF_SLOWEST),
	MW_RADIO("Slow", "vis-afalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_AFALLOFF_SLOW, NULL, &cfg.analyzer_falloff,
		 MAINWIN_VIS_AFALLOFF_SLOWEST),
	MW_RADIO("Medium", "vis-afalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_AFALLOFF_MEDIUM, NULL, &cfg.analyzer_falloff,
		 MAINWIN_VIS_AFALLOFF_SLOWEST),
	MW_RADIO("Fast", "vis-afalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_AFALLOFF_FAST, NULL, &cfg.analyzer_falloff,
		 MAINWIN_VIS_AFALLOFF_SLOWEST),
	MW_RADIO("Fastest", "vis-afalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_AFALLOFF_FASTEST, NULL, &cfg.analyzer_falloff,
		 MAINWIN_VIS_AFALLOFF_SLOWEST),
	MW_END,
	MW_SUBMENU("Peaks Falloff"),
	MW_RADIO("Slowest", "vis-pfalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_PFALLOFF_SLOWEST, NULL, &cfg.peaks_falloff,
		 MAINWIN_VIS_PFALLOFF_SLOWEST),
	MW_RADIO("Slow", "vis-pfalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_PFALLOFF_SLOW, NULL, &cfg.peaks_falloff,
		 MAINWIN_VIS_PFALLOFF_SLOWEST),
	MW_RADIO("Medium", "vis-pfalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_PFALLOFF_MEDIUM, NULL, &cfg.peaks_falloff,
		 MAINWIN_VIS_PFALLOFF_SLOWEST),
	MW_RADIO("Fast", "vis-pfalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_PFALLOFF_FAST, NULL, &cfg.peaks_falloff,
		 MAINWIN_VIS_PFALLOFF_SLOWEST),
	MW_RADIO("Fastest", "vis-pfalloff", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_PFALLOFF_FASTEST, NULL, &cfg.peaks_falloff,
		 MAINWIN_VIS_PFALLOFF_SLOWEST),
	MW_END,
	MW_PLAIN("Visualization plugins", "vis-plugins", MAINWIN_MENU_VIS,
		 MAINWIN_VIS_PLUGINS, "<Control>V"),
	MW_END,

	MW_ROOT(MAINWIN_MENU_GENERAL),
	MW_PLAIN("About XMMS", "gen-about", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_ABOUT, NULL),
	MW_SECTION,
	MW_PLAIN("Play File", "gen-play-file", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_PLAYFILE, "L"),
	MW_PLAIN("Play Directory", "gen-play-directory",
		 MAINWIN_MENU_GENERAL, MAINWIN_GENERAL_PLAYDIRECTORY,
		 "<Shift>L"),
	MW_PLAIN("Play Location", "gen-play-location", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_PLAYLOCATION, "<Control>L"),
	MW_PLAIN("View File Info", "gen-file-info", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_FILEINFO, "<Control>3"),
	MW_SECTION,
	MW_TOGGLE("Main Window", "gen-show-main", MAINWIN_MENU_GENERAL,
		  MAINWIN_GENERAL_SHOWMWIN, "<Alt>W", &cfg.player_visible),
	MW_TOGGLE("Playlist Editor", "gen-show-playlist",
		  MAINWIN_MENU_GENERAL, MAINWIN_GENERAL_SHOWPLWIN,
		  "<Alt>E", &cfg.playlist_visible),
	MW_TOGGLE("Graphical EQ", "gen-show-eq", MAINWIN_MENU_GENERAL,
		  MAINWIN_GENERAL_SHOWEQWIN, "<Alt>G",
		  &cfg.equalizer_visible),
	MW_PLAIN("Bring windows into view", "gen-bring-into-view",
		 MAINWIN_MENU_GENERAL, MAINWIN_GENERAL_BRING_INTO_VIEW,
		 "<Control><Shift>B"),
	MW_SUBMENU_REF("Options", MAINWIN_MENU_OPTIONS),
	MW_SUBMENU("Playback"),
	MW_SECTION,
	MW_PLAIN("Previous", "gen-prev", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_PREV, "Z"),
	MW_PLAIN("Play", "gen-play", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_PLAY, "X"),
	MW_PLAIN("Pause", "gen-pause", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_PAUSE, "C"),
	MW_PLAIN("Stop", "gen-stop", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_STOP, "V"),
	MW_PLAIN("Next", "gen-next", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_NEXT, "B"),
	MW_SECTION,
	MW_PLAIN("Back 5 Seconds", "gen-back5", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_BACK5SEC, NULL),
	MW_PLAIN("Fwd 5 Seconds", "gen-fwd5", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_FWD5SEC, NULL),
	MW_PLAIN("Start of List", "gen-start", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_START, "<Control>Z"),
	MW_PLAIN("10 Tracks Back", "gen-back10", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_BACK10, NULL),
	MW_PLAIN("10 Tracks Fwd", "gen-fwd10", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_FWD10, NULL),
	MW_SECTION,
	MW_PLAIN("Jump to Time", "gen-jump-to-time", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_JTT, "<Control>J"),
	MW_PLAIN("Jump to File", "gen-jump-to-file", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_JTF, "J"),
	MW_PLAIN("Clear Queue", "gen-clear-queue", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_CQUEUE, "<Shift>Q"),
	MW_END,
	MW_SUBMENU_REF("Visualization", MAINWIN_MENU_VIS),
	MW_SECTION,
	MW_PLAIN("Exit", "gen-exit", MAINWIN_MENU_GENERAL,
		 MAINWIN_GENERAL_EXIT, "<Control>Q"),
	MW_END
};

const MainwinMenuEntry *mainwin_menu_table(gsize *count)
{
	*count = G_N_ELEMENTS(mainwin_menu_entries);
	return mainwin_menu_entries;
}

const MainwinMenuEntry *mainwin_menu_find(const gchar * id)
{
	gsize i;

	for (i = 0; i < G_N_ELEMENTS(mainwin_menu_entries); i++)
	{
		if (mainwin_menu_entries[i].row == MAINWIN_MENU_ROW_ITEM &&
		    !g_strcmp0(mainwin_menu_entries[i].id, id))
			return &mainwin_menu_entries[i];
	}
	return NULL;
}

const gchar *mainwin_menu_entry_label(const MainwinMenuEntry *entry)
{
	if (entry->row != MAINWIN_MENU_ROW_ITEM ||
	    g_strcmp0(entry->id, "opt-double-size"))
		return entry->label;
	if (cfg.skin_baseline_scale >= XMMS_SKIN_MAX_SCALE)
		return N_("Maximum size");
	if (cfg.skin_baseline_scale >= XMMS_SKIN_MAX_SCALE - 1)
		return N_("Triple size");
	return N_("Double size");
}

gboolean mainwin_menu_entry_enabled(const MainwinMenuEntry *entry)
{
	if (entry->row == MAINWIN_MENU_ROW_ITEM &&
	    !g_strcmp0(entry->id, "opt-double-size"))
		return cfg.skin_baseline_scale < XMMS_SKIN_MAX_SCALE;
	return TRUE;
}

gint mainwin_menu_entry_state(const MainwinMenuEntry *entry)
{
	if (!entry->value)
		return 0;
	if (entry->kind == MAINWIN_MENU_KIND_RADIO)
		return entry->base + *entry->value;
	return *entry->value != 0;
}
