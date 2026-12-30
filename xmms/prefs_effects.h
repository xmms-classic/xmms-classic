#ifndef XMMS_PREFS_EFFECTS_H
#define XMMS_PREFS_EFFECTS_H

#include <glib.h>

enum
{
	PREFS_EFFECT_TITLEBAR = 1u << 0,
	PREFS_EFFECT_SCALE = 1u << 1,
	PREFS_EFFECT_INFO_SCAN = 1u << 2,
	PREFS_EFFECT_SCROLL = 1u << 3,
	PREFS_EFFECT_XFONT = 1u << 4,
	PREFS_EFFECT_PLAYLIST_FONT = 1u << 5,
	PREFS_EFFECT_PLAYLIST_UPDATE = 1u << 6,
	PREFS_EFFECT_TITLE_TEXT = 1u << 7,
	PREFS_EFFECT_DRAW_MAIN = 1u << 8,
	PREFS_EFFECT_DRAW_PLAYLIST = 1u << 9,
	PREFS_EFFECT_DRAW_EQUALIZER = 1u << 10,
	PREFS_EFFECT_DECORATIONS = 1u << 11,
	PREFS_EFFECT_ENLARGE = 1u << 12,
	PREFS_EFFECT_ENLARGE_MENU = 1u << 13
};

guint prefs_effects_key_mask(const gchar *key);
guint prefs_effects_sync_key_mask(const gchar *key);
void prefs_effects_apply(guint mask);

#endif
