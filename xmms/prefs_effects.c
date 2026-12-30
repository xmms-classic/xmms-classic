#include "xmms.h"
#include "main_internal.h"
#include "equalizer_internal.h"
#include "playlistwin_internal.h"
#include "prefs_effects.h"

extern PButton *equalizerwin_close;

static void toggle_wm_decorations(void)
{
	mainwin_recreate();
	equalizerwin_recreate();
	playlistwin_recreate();
	hint_set_always(cfg.always_on_top);
	hint_set_sticky(cfg.sticky);
	hint_set_skip_winlist(equalizerwin);
	hint_set_skip_winlist(playlistwin);
}

static void apply_titlebar_dim(void)
{
	gboolean dim = cfg.dim_titlebar;
	gboolean main_on = !dim || mainwin_focus, eq_on = !dim || equalizerwin_focus;
	gboolean pl_on = !dim || playlistwin_focus;

	mainwin_menubtn->pb_allow_draw = main_on;
	mainwin_minimize->pb_allow_draw = main_on;
	mainwin_shade->pb_allow_draw = main_on;
	mainwin_close->pb_allow_draw = main_on;
	equalizerwin_close->pb_allow_draw = eq_on;
	playlistwin_shade->pb_allow_draw = pl_on;
	playlistwin_close->pb_allow_draw = pl_on;
}

static void apply_enlarge_menu(void)
{
	if (mainwin_menurow)
	{
		mainwin_menurow->mr_doublesize_selected = cfg.skin_enlarge;
		draw_widget(mainwin_menurow);
	}
	mainwin_menu_set_checked("opt-double-size", cfg.skin_enlarge);
}

static void apply_enlarge_choice(gboolean resize)
{
	gint baseline = CLAMP(cfg.skin_baseline_scale, 1, XMMS_SKIN_MAX_SCALE);
	gint scale = MIN(baseline + (cfg.skin_enlarge ? 1 : 0),
			 XMMS_SKIN_MAX_SCALE);

	apply_enlarge_menu();
	if (resize)
		skinnedwin_set_scale_all(scale);
}

void prefs_effects_apply(guint mask)
{
	if (!mainwin_info || !main_sw || !equalizer_sw)
		return;
	if (mask & PREFS_EFFECT_TITLEBAR)
		apply_titlebar_dim();
	if (mask & PREFS_EFFECT_SCALE)
		skinnedwin_set_scale(equalizer_sw, EQUALIZER_SCALE);
	if (mask & PREFS_EFFECT_INFO_SCAN)
		playlist_start_get_info_scan();
	if ((mask & PREFS_EFFECT_SCROLL) && mainwin_info->tb_timeout_tag)
	{
		textbox_set_scroll(mainwin_info, FALSE);
		textbox_set_scroll(mainwin_info, TRUE);
	}
	if (mask & PREFS_EFFECT_XFONT)
		textbox_set_xfont(mainwin_info, cfg.mainwin_use_xfont,
				  cfg.mainwin_font);
	if (mask & PREFS_EFFECT_PLAYLIST_FONT)
		playlist_list_set_font(cfg.playlist_font,
				       cfg.playlist_font_scale);
	if (mask & PREFS_EFFECT_PLAYLIST_UPDATE)
		playlistwin_update_list();
	if (mask & PREFS_EFFECT_TITLE_TEXT)
		mainwin_set_info_text();
	if (mask & PREFS_EFFECT_DRAW_MAIN)
		skinnedwin_draw(main_sw, TRUE);
	if (mask & PREFS_EFFECT_DRAW_PLAYLIST)
		draw_playlist_window(TRUE);
	if (mask & PREFS_EFFECT_DRAW_EQUALIZER)
		skinnedwin_draw(equalizer_sw, TRUE);
	if (mask & PREFS_EFFECT_DECORATIONS)
		toggle_wm_decorations();
	if (mask & (PREFS_EFFECT_ENLARGE | PREFS_EFFECT_ENLARGE_MENU))
		apply_enlarge_choice((mask & PREFS_EFFECT_ENLARGE) != 0);
}

guint prefs_effects_key_mask(const gchar *key)
{
	if (g_strcmp0(key, "dim_titlebar") == 0)
		return PREFS_EFFECT_TITLEBAR | PREFS_EFFECT_DRAW_MAIN |
		       PREFS_EFFECT_DRAW_PLAYLIST | PREFS_EFFECT_DRAW_EQUALIZER;
	if (g_strcmp0(key, "eq_doublesize_linked") == 0)
		return PREFS_EFFECT_SCALE | PREFS_EFFECT_DRAW_EQUALIZER;
	if (g_strcmp0(key, "skin_enlarge") == 0)
		return PREFS_EFFECT_ENLARGE | PREFS_EFFECT_DRAW_MAIN |
		       PREFS_EFFECT_DRAW_PLAYLIST |
		       PREFS_EFFECT_DRAW_EQUALIZER;
	if (g_strcmp0(key, "get_info_on_load") == 0)
		return PREFS_EFFECT_INFO_SCAN;
	if (g_strcmp0(key, "smooth_title_scroll") == 0)
		return PREFS_EFFECT_SCROLL;
	if (g_strcmp0(key, "mainwin_use_xfont") == 0 ||
	    g_strcmp0(key, "mainwin_font") == 0)
		return PREFS_EFFECT_XFONT | PREFS_EFFECT_DRAW_MAIN;
	if (g_strcmp0(key, "playlist_font") == 0)
		return PREFS_EFFECT_PLAYLIST_FONT | PREFS_EFFECT_PLAYLIST_UPDATE |
		       PREFS_EFFECT_DRAW_PLAYLIST;
	if (g_strcmp0(key, "use_pl_metadata") == 0 ||
	    g_strcmp0(key, "show_numbers_in_pl") == 0 ||
	    g_strcmp0(key, "convert_underscore") == 0 ||
	    g_strcmp0(key, "convert_%20") == 0 ||
	    g_strcmp0(key, "use_fontsets") == 0)
		return PREFS_EFFECT_PLAYLIST_UPDATE | PREFS_EFFECT_DRAW_PLAYLIST;
	if (g_strcmp0(key, "generic_title_format") == 0)
		return PREFS_EFFECT_TITLE_TEXT | PREFS_EFFECT_DRAW_MAIN;
	if (g_strcmp0(key, "always_show_cb") == 0)
		return PREFS_EFFECT_DRAW_MAIN;
	if (g_strcmp0(key, "show_wm_decorations") == 0)
		return PREFS_EFFECT_DECORATIONS;
	return 0;
}

guint prefs_effects_sync_key_mask(const gchar *key)
{
	if (g_strcmp0(key, "skin_enlarge") == 0)
		return PREFS_EFFECT_ENLARGE_MENU;
	return prefs_effects_key_mask(key);
}
