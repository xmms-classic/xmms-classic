#include "xmms.h"
#include "main_internal.h"
#include "equalizer_internal.h"
#include "playlistwin_internal.h"
#include "prefs_config.h"
#include "libxmms/trace.h"

#include <stddef.h>
#include <string.h>

extern PButton *equalizerwin_close;

static guint prefs_flush_id;
static gboolean prefs_dirty;
static guint prefs_effect_mask;

enum
{
	EFFECT_TITLEBAR = 1u << 0,
	EFFECT_SCALE = 1u << 1,
	EFFECT_INFO_SCAN = 1u << 2,
	EFFECT_SCROLL = 1u << 3,
	EFFECT_XFONT = 1u << 4,
	EFFECT_PLAYLIST_FONT = 1u << 5,
	EFFECT_PLAYLIST_UPDATE = 1u << 6,
	EFFECT_TITLE_TEXT = 1u << 7,
	EFFECT_DRAW_MAIN = 1u << 8,
	EFFECT_DRAW_PLAYLIST = 1u << 9,
	EFFECT_DRAW_EQUALIZER = 1u << 10,
	EFFECT_DECORATIONS = 1u << 11
};

typedef enum
{
	PREFS_BOOL, PREFS_INT, PREFS_UINT, PREFS_STRING
} PrefsValueType;

typedef struct
{
	const gchar *key;
	PrefsValueType type;
	gsize offset;
	const gchar *fallback;
} PrefsKey;

static const PrefsKey prefs_keys[] = {
	{ "allow_multiple_instances", PREFS_BOOL,
	  offsetof(Config, allow_multiple_instances) },
	{ "use_realtime", PREFS_BOOL, offsetof(Config, use_realtime) },
	{ "always_show_cb", PREFS_BOOL, offsetof(Config, always_show_cb) },
	{ "convert_underscore", PREFS_BOOL, offsetof(Config, convert_underscore) },
	{ "convert_%20", PREFS_BOOL, offsetof(Config, convert_twenty) },
	{ "show_numbers_in_pl", PREFS_BOOL, offsetof(Config, show_numbers_in_pl) },
	{ "snap_windows", PREFS_BOOL, offsetof(Config, snap_windows) },
	{ "save_window_positions", PREFS_BOOL, offsetof(Config, save_window_position) },
	{ "dim_titlebar", PREFS_BOOL, offsetof(Config, dim_titlebar) },
	{ "get_info_on_load", PREFS_BOOL, offsetof(Config, get_info_on_load) },
	{ "get_info_on_demand", PREFS_BOOL, offsetof(Config, get_info_on_demand) },
	{ "eq_doublesize_linked", PREFS_BOOL, offsetof(Config, eq_doublesize_linked) },
	{ "sort_jump_to_file", PREFS_BOOL, offsetof(Config, sort_jump_to_file) },
	{ "use_pl_metadata", PREFS_BOOL, offsetof(Config, use_pl_metadata) },
	{ "smooth_title_scroll", PREFS_BOOL, offsetof(Config, smooth_title_scroll) },
	{ "use_backslash_as_dir_delimiter", PREFS_BOOL,
	  offsetof(Config, use_backslash_as_dir_delimiter) },
	{ "show_wm_decorations", PREFS_BOOL, offsetof(Config, show_wm_decorations) },
	{ "pause_between_songs", PREFS_BOOL, offsetof(Config, pause_between_songs) },
	{ "pause_between_songs_time", PREFS_INT, offsetof(Config, pause_between_songs_time) },
	{ "snap_distance", PREFS_UINT, offsetof(Config, snap_distance) },
	{ "mouse_wheel_change", PREFS_INT, offsetof(Config, mouse_change) },
	{ "use_fontsets", PREFS_BOOL, offsetof(Config, use_fontsets) },
	{ "mainwin_use_xfont", PREFS_BOOL, offsetof(Config, mainwin_use_xfont) },
	{ "playlist_font", PREFS_STRING, offsetof(Config, playlist_font) },
	{ "mainwin_font", PREFS_STRING, offsetof(Config, mainwin_font) },
	{ "generic_title_format", PREFS_STRING, offsetof(Config, gentitle_format) },
	{ "eqpreset_default_file", PREFS_STRING,
	  offsetof(Config, eqpreset_default_file),
	  XMMS_DEFAULT_EQPRESET_DEFAULT_FILE },
	{ "eqpreset_extension", PREFS_STRING,
	  offsetof(Config, eqpreset_extension),
	  XMMS_DEFAULT_EQPRESET_EXTENSION }
};
typedef struct
{
	const PrefsKey *entry;
	gboolean boolean;
	gint integer;
	guint uint_value;
	gchar *string;
	gchar *canonical;
}
ParsedEdit;

static void free_parsed_edits(ParsedEdit *parsed, guint count)
{
	guint i;

	for (i = 0; i < count; i++)
	{
		g_free(parsed[i].canonical);
		g_free(parsed[i].string);
	}
	g_free(parsed);
}

static const PrefsKey *find_key(const gchar *section, const gchar *key)
{
	guint i;
	if (g_strcmp0(section, "xmms") != 0 || !key)
		return NULL;
	for (i = 0; i < G_N_ELEMENTS(prefs_keys); i++)
	{
		if (g_strcmp0(prefs_keys[i].key, key) == 0)
			return &prefs_keys[i];
	}
	return NULL;
}

static gpointer field_address(const PrefsKey *entry)
{
	return (guint8 *) &cfg + entry->offset;
}

static gboolean parse_boolean(const gchar *value, gboolean *out)
{
	if (!value)
		return FALSE;
	if (g_ascii_strcasecmp(value, "TRUE") == 0 ||
	    g_ascii_strcasecmp(value, "YES") == 0 ||
	    g_strcmp0(value, "1") == 0)
		*out = TRUE;
	else if (g_ascii_strcasecmp(value, "FALSE") == 0 ||
		 g_ascii_strcasecmp(value, "NO") == 0 ||
		 g_strcmp0(value, "0") == 0)
		*out = FALSE;
	else
		return FALSE;
	return TRUE;
}

static gboolean parse_integer(const gchar *value, gint64 *out)
{
	gchar *end = NULL;
	if (!value || !*value)
		return FALSE;
	*out = g_ascii_strtoll(value, &end, 10);
	return end && *end == '\0';
}

gboolean prefs_config_known(const gchar *section, const gchar *key)
{
	return find_key(section, key) != NULL;
}

static gchar *config_key_text(const PrefsKey *entry)
{
	switch (entry->type)
	{
	case PREFS_BOOL:
		return g_strdup(*(gboolean *) field_address(entry) ?
				"TRUE" : "FALSE");
	case PREFS_INT:
		return g_strdup_printf("%d", *(gint *) field_address(entry));
	case PREFS_UINT:
		return g_strdup_printf("%u", *(guint *) field_address(entry));
	case PREFS_STRING:
		{
			gchar *field = *(gchar **) field_address(entry);

			return g_strdup(field ? field :
					(entry->fallback ? entry->fallback : ""));
		}
	}
	return NULL;
}

gboolean prefs_config_get(const gchar *section, const gchar *key,
			  gchar **value)
{
	const PrefsKey *entry = find_key(section, key);
	if (!entry || !value)
		return FALSE;
	*value = config_key_text(entry);
	return TRUE;
}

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

static void apply_effects(guint mask)
{
	if (!mainwin_info || !main_sw || !equalizer_sw)
		return;
	if (mask & EFFECT_TITLEBAR)
		apply_titlebar_dim();
	if (mask & EFFECT_SCALE)
		skinnedwin_set_scale(equalizer_sw, EQUALIZER_SCALE);
	if (mask & EFFECT_INFO_SCAN)
		playlist_start_get_info_scan();
	if ((mask & EFFECT_SCROLL) && mainwin_info->tb_timeout_tag)
	{
		textbox_set_scroll(mainwin_info, FALSE);
		textbox_set_scroll(mainwin_info, TRUE);
	}
	if (mask & EFFECT_XFONT)
		textbox_set_xfont(mainwin_info, cfg.mainwin_use_xfont,
				  cfg.mainwin_font);
	if (mask & EFFECT_PLAYLIST_FONT)
		playlist_list_set_font(cfg.playlist_font,
				       cfg.playlist_font_scale);
	if (mask & EFFECT_PLAYLIST_UPDATE)
		playlistwin_update_list();
	if (mask & EFFECT_TITLE_TEXT)
		mainwin_set_info_text();
	if (mask & EFFECT_DRAW_MAIN)
		skinnedwin_draw(main_sw, TRUE);
	if (mask & EFFECT_DRAW_PLAYLIST)
		draw_playlist_window(TRUE);
	if (mask & EFFECT_DRAW_EQUALIZER)
		skinnedwin_draw(equalizer_sw, TRUE);
	if (mask & EFFECT_DECORATIONS)
		toggle_wm_decorations();
}

static gboolean flush_prefs(gpointer data)
{
	gint64 started;
	gint64 disk_started;
	guint mask;

	(void) data;
	prefs_flush_id = 0;
	if (!prefs_dirty)
		return G_SOURCE_REMOVE;
	prefs_dirty = FALSE;
	mask = prefs_effect_mask;
	prefs_effect_mask = 0;
	started = g_get_monotonic_time();
	xmms_trace_stage("config.flush.begin", NULL);
	if (mask)
		apply_effects(mask);
	xmms_trace_stage("config.disk-write.begin", NULL);
	disk_started = g_get_monotonic_time();
	save_config();
	xmms_trace_stage_waited("config.disk-write.end", disk_started);
	xmms_trace_stage_waited("config.flush.end", started);
	return G_SOURCE_REMOVE;
}

static void schedule_flush(void)
{
	prefs_dirty = TRUE;
	if (prefs_flush_id)
		g_source_remove(prefs_flush_id);
	prefs_flush_id = g_timeout_add(75, flush_prefs, NULL);
}

static guint key_effects(const gchar *key)
{
	if (g_strcmp0(key, "dim_titlebar") == 0)
		return EFFECT_TITLEBAR | EFFECT_DRAW_MAIN |
		       EFFECT_DRAW_PLAYLIST | EFFECT_DRAW_EQUALIZER;
	if (g_strcmp0(key, "eq_doublesize_linked") == 0)
		return EFFECT_SCALE | EFFECT_DRAW_EQUALIZER;
	if (g_strcmp0(key, "get_info_on_load") == 0)
		return EFFECT_INFO_SCAN;
	if (g_strcmp0(key, "smooth_title_scroll") == 0)
		return EFFECT_SCROLL;
	if (g_strcmp0(key, "mainwin_use_xfont") == 0 ||
	    g_strcmp0(key, "mainwin_font") == 0)
		return EFFECT_XFONT | EFFECT_DRAW_MAIN;
	if (g_strcmp0(key, "playlist_font") == 0)
		return EFFECT_PLAYLIST_FONT | EFFECT_PLAYLIST_UPDATE |
		       EFFECT_DRAW_PLAYLIST;
	if (g_strcmp0(key, "use_pl_metadata") == 0 ||
	    g_strcmp0(key, "show_numbers_in_pl") == 0 ||
	    g_strcmp0(key, "convert_underscore") == 0 ||
	    g_strcmp0(key, "convert_%20") == 0 ||
	    g_strcmp0(key, "use_fontsets") == 0)
		return EFFECT_PLAYLIST_UPDATE | EFFECT_DRAW_PLAYLIST;
	if (g_strcmp0(key, "generic_title_format") == 0)
		return EFFECT_TITLE_TEXT | EFFECT_DRAW_MAIN;
	if (g_strcmp0(key, "always_show_cb") == 0)
		return EFFECT_DRAW_MAIN;
	if (g_strcmp0(key, "show_wm_decorations") == 0)
		return EFFECT_DECORATIONS;
	return 0;
}

static gboolean parse_edit(const PrefsConfigEdit *edit, ParsedEdit *parsed)
{
	const PrefsKey *entry;
	memset(parsed, 0, sizeof (*parsed));
	if (!edit || !edit->key || !edit->value || !edit->baseline ||
	    !(entry = find_key(edit->section, edit->key)))
		return FALSE;
	parsed->entry = entry;
	switch (entry->type)
	{
	case PREFS_BOOL:
		if (!parse_boolean(edit->value, &parsed->boolean))
			return FALSE;
		parsed->canonical = g_strdup(parsed->boolean ? "TRUE" : "FALSE");
		break;
	case PREFS_INT:
		{
			gint64 number = 0;

			if (!parse_integer(edit->value, &number))
				return FALSE;
			if (g_strcmp0(entry->key,
				      "pause_between_songs_time") == 0)
				number = CLAMP(number, XMMS_PAUSE_MIN,
					       XMMS_PAUSE_MAX);
			else if (g_strcmp0(entry->key,
					   "mouse_wheel_change") == 0)
				number = CLAMP(number, XMMS_MOUSE_MIN,
					       XMMS_MOUSE_MAX);
			parsed->integer = (gint) number;
			parsed->canonical = g_strdup_printf("%d",
							   parsed->integer);
			break;
		}
	case PREFS_UINT:
		{
			gint64 number = 0;

			if (!parse_integer(edit->value, &number) || number < 0)
				return FALSE;
			if (g_strcmp0(entry->key, "snap_distance") == 0)
				number = CLAMP(number, XMMS_SNAP_MIN,
					       XMMS_SNAP_MAX);
			parsed->uint_value = (guint) number;
			parsed->canonical = g_strdup_printf("%u",
							   parsed->uint_value);
			break;
		}
	case PREFS_STRING:
		parsed->string = g_strdup(edit->value);
		parsed->canonical = g_strdup(edit->value);
		break;
	}
	return TRUE;
}

static void apply_parsed_edit(ParsedEdit *parsed)
{
	const PrefsKey *entry = parsed->entry;
	switch (entry->type)
	{
	case PREFS_BOOL:
		*(gboolean *) field_address(entry) = parsed->boolean;
		break;
	case PREFS_INT:
		*(gint *) field_address(entry) = parsed->integer;
		break;
	case PREFS_UINT:
		*(guint *) field_address(entry) = parsed->uint_value;
		break;
	case PREFS_STRING:
		g_free(*(gchar **) field_address(entry));
		*(gchar **) field_address(entry) = parsed->string;
		parsed->string = NULL;
		break;
	}
}

gboolean prefs_config_apply(const PrefsConfigEdit *edits, guint n_edits,
			    guint8 *statuses)
{
	ParsedEdit *parsed;
	GHashTable *seen;
	guint i;
	guint effects = 0;
	gboolean any_changed = FALSE;

	if (n_edits == 0)
		return TRUE;
	if (!edits || !statuses || n_edits > XMMS_CONFIG_APPLY_MAX)
		return FALSE;
	parsed = g_new0(ParsedEdit, n_edits);
	seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	for (i = 0; i < n_edits; i++)
	{
		gchar *identity;

		if (!parse_edit(&edits[i], &parsed[i]))
			goto invalid;
		identity = g_strconcat(edits[i].section, "\x1f",
				       edits[i].key, NULL);
		if (g_hash_table_contains(seen, identity))
		{
			g_free(identity);
			goto invalid;
		}
		g_hash_table_add(seen, identity);
	}
	g_hash_table_destroy(seen);
	for (i = 0; i < n_edits; i++)
	{
		const gchar *key = parsed[i].entry->key;
		gchar *current = config_key_text(parsed[i].entry);
		gboolean baseline_matches = g_strcmp0(current,
						      edits[i].baseline) == 0;
		gboolean desired_matches =
			g_strcmp0(current, parsed[i].canonical) == 0;
		gboolean conflict = !baseline_matches && !desired_matches;
		gboolean changed = !conflict && !desired_matches;
		const gchar *state;

		statuses[i] = conflict ? XMMS_CONFIG_APPLY_CONFLICT :
			XMMS_CONFIG_APPLY_OK;
		if (changed)
		{
			apply_parsed_edit(&parsed[i]);
			effects |= key_effects(key);
			any_changed = TRUE;
			if (g_strcmp0(key, "use_pl_metadata") == 0)
				playlist_persist_format_changed();
		}
		if (xmms_trace_enabled())
		{
			gchar detail[96];

			state = conflict ? "conflict" : (changed ? "changed" : "unchanged");
			g_snprintf(detail, sizeof (detail), "%s key=%s",
				   state, key);
			xmms_trace_stage("config.set", detail);
		}
		g_free(current);
		g_free(parsed[i].canonical);
		g_free(parsed[i].string);
	}
	g_free(parsed);
	if (any_changed)
	{
		prefs_effect_mask |= effects;
		schedule_flush();
	}
	return TRUE;
invalid:
	g_hash_table_destroy(seen);
	free_parsed_edits(parsed, i + 1);
	return FALSE;
}

gboolean prefs_config_set(const gchar *section, const gchar *key,
			  const gchar *value)
{
	PrefsConfigEdit edit;
	guint8 status = 0;
	gboolean ok;

	if (!value || !prefs_config_known(section, key))
		return FALSE;
	edit.section = section;
	edit.key = key;
	edit.value = value;
	{
		gchar *baseline = NULL;

		prefs_config_get(section, key, &baseline);
		edit.baseline = baseline;
		ok = prefs_config_apply(&edit, 1, &status);
		g_free(baseline);
	}
	return ok && status == XMMS_CONFIG_APPLY_OK;
}

void prefs_config_flush(void)
{
	if (prefs_flush_id)
	{
		g_source_remove(prefs_flush_id);
		prefs_flush_id = 0;
	}
	flush_prefs(NULL);
}
