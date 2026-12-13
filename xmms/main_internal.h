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

#ifndef XMMS_MAIN_INTERNAL_H
#define XMMS_MAIN_INTERNAL_H

#include "xmms.h"
#include <gdk/x11/gdkx.h>
#include <X11/Xatom.h>
#include <X11/extensions/shape.h>
#include <getopt.h>
#include <signal.h>
#include <ctype.h>
#include <fcntl.h>
#ifdef HAVE_SCHED_H
# include <sched.h>
#elif defined HAVE_SYS_SCHED_H
# include <sys/sched.h>
#endif
#include "libxmms/configfile.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/util.h"
#include "libxmms/dirbrowser.h"
#include "outputplugin.h"

/* Menu identifier contract shared by the menu model, builder and callbacks. */
enum
{
	MAINWIN_OPT_PREFS, MAINWIN_OPT_SKIN, MAINWIN_OPT_RELOADSKIN,
	MAINWIN_OPT_REPEAT, MAINWIN_OPT_SHUFFLE, MAINWIN_OPT_NPA,
	MAINWIN_OPT_TELAPSED, MAINWIN_OPT_TREMAINING, MAINWIN_OPT_TDISPLAY,
	MAINWIN_OPT_ALWAYS, MAINWIN_OPT_STICKY, MAINWIN_OPT_WS, MAINWIN_OPT_PWS,
	MAINWIN_OPT_EQWS, MAINWIN_OPT_DOUBLESIZE, MAINWIN_OPT_EASY_MOVE
};

enum
{
	MAINWIN_SONGNAME_FILEINFO, MAINWIN_SONGNAME_JTF, MAINWIN_SONGNAME_JTT, MAINWIN_SONGNAME_SCROLL
};

enum
{
	MAINWIN_VIS_ANALYZER, MAINWIN_VIS_SCOPE, MAINWIN_VIS_OFF,
	MAINWIN_VIS_ANALYZER_NORMAL, MAINWIN_VIS_ANALYZER_FIRE, MAINWIN_VIS_ANALYZER_VLINES,
	MAINWIN_VIS_ANALYZER_LINES, MAINWIN_VIS_ANALYZER_BARS, MAINWIN_VIS_ANALYZER_PEAKS,
	MAINWIN_VIS_SCOPE_DOT, MAINWIN_VIS_SCOPE_LINE, MAINWIN_VIS_SCOPE_SOLID,
	MAINWIN_VIS_VU_NORMAL, MAINWIN_VIS_VU_SMOOTH,
	MAINWIN_VIS_REFRESH_FULL, MAINWIN_VIS_REFRESH_HALF, MAINWIN_VIS_REFRESH_QUARTER, MAINWIN_VIS_REFRESH_EIGHTH,
	MAINWIN_VIS_AFALLOFF_SLOWEST, MAINWIN_VIS_AFALLOFF_SLOW, MAINWIN_VIS_AFALLOFF_MEDIUM, MAINWIN_VIS_AFALLOFF_FAST, MAINWIN_VIS_AFALLOFF_FASTEST,
	MAINWIN_VIS_PFALLOFF_SLOWEST, MAINWIN_VIS_PFALLOFF_SLOW, MAINWIN_VIS_PFALLOFF_MEDIUM, MAINWIN_VIS_PFALLOFF_FAST, MAINWIN_VIS_PFALLOFF_FASTEST,
	MAINWIN_VIS_PLUGINS
};

enum
{
	MAINWIN_GENERAL_ABOUT, MAINWIN_GENERAL_PLAYFILE, MAINWIN_GENERAL_PLAYDIRECTORY,
	MAINWIN_GENERAL_PLAYLOCATION, MAINWIN_GENERAL_FILEINFO,
	MAINWIN_GENERAL_SHOWMWIN, MAINWIN_GENERAL_SHOWPLWIN,
	MAINWIN_GENERAL_SHOWEQWIN, MAINWIN_GENERAL_PREV, MAINWIN_GENERAL_PLAY,
	MAINWIN_GENERAL_PAUSE, MAINWIN_GENERAL_STOP, MAINWIN_GENERAL_NEXT,
	MAINWIN_GENERAL_STOPFADE, MAINWIN_GENERAL_BACK5SEC,
	MAINWIN_GENERAL_FWD5SEC, MAINWIN_GENERAL_START, MAINWIN_GENERAL_BACK10,
	MAINWIN_GENERAL_FWD10, MAINWIN_GENERAL_JTT, MAINWIN_GENERAL_JTF,
	MAINWIN_GENERAL_CQUEUE, MAINWIN_GENERAL_EXIT
};

enum
{
	MAINWIN_MENU_OPTIONS, MAINWIN_MENU_SONGNAME, MAINWIN_MENU_VIS,
	MAINWIN_MENU_GENERAL
};

#define MAINWIN_MENU_ITEM(menu, item) \
	GUINT_TO_POINTER((((guint) (menu)) << 16) | (guint) (item))
#define MAINWIN_MENU_OF(data) ((guint) GPOINTER_TO_UINT(data) >> 16)
#define MAINWIN_ITEM_OF(data) ((guint) GPOINTER_TO_UINT(data) & 0xffff)
#define MW(name) "mw." #name

enum
{
	VOLSET_STARTUP, VOLSET_UPDATE, VOLUME_ADJUSTED, VOLUME_SET
};

enum
{
	MAINWIN_VIS_ACTIVE_MAINWIN, MAINWIN_VIS_ACTIVE_PLAYLISTWIN
};

extern cairo_surface_t *mainwin_bg;
extern GList *mainwin_wlist;
extern Vis *active_vis;
extern gboolean mainwin_force_redraw;
extern gboolean playlist_font_scale_from_config;
extern gboolean xmms_first_run;
extern gchar *mainwin_title_text;
extern gint skin_scale_target;
extern pthread_mutex_t title_mutex;
extern gchar *plugin_dir_list[];

extern gboolean mainwin_focus;
extern gint mainwin_timeout_tag;

extern PButton *mainwin_menubtn, *mainwin_minimize, *mainwin_shade,
	*mainwin_close;
extern TButton *mainwin_shuffle, *mainwin_repeat, *mainwin_eq, *mainwin_pl;
extern TextBox *mainwin_info;
extern MenuRow *mainwin_menurow;
extern HSlider *mainwin_balance;
extern PlayStatus *mainwin_playstatus;
extern Vis *mainwin_vis;
extern SVis *mainwin_svis;

#include "mainwin_menu.h"
#include "mainwin_menu_build.h"
#include "mainwin_config.h"
#include "mainwin_window.h"
#include "mainwin_view.h"
#include "mainwin_events.h"
#include "mainwin_dialogs.h"
#include "mainwin_list.h"
#include "mainwin_playlist_dialog.h"
#include "mainwin_jtf.h"
#include "mainwin_queue.h"
#include "mainwin_controls.h"
#include "mainwin_menu_cb.h"
#include "mainwin_icons.h"
#include "mainwin_create.h"
#include "mainwin_idle.h"
#include "mainwin_volume.h"
#include "cmdline.h"


#endif /* XMMS_MAIN_INTERNAL_H */
