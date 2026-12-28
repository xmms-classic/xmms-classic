#include "xmms.h"
#include "main_internal.h"
#include "equalizer_internal.h"
#include "playlistwin_internal.h"
#include "prefs_config.h"
#include "libxmms/trace.h"

#include <stddef.h>

extern PButton *equalizerwin_close;

static guint prefs_flush_id;
static gboolean prefs_dirty;
static gboolean prefs_decorations_changed;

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
	{ "convert_underscore", PREFS_BOOL,
	  offsetof(Config, convert_underscore) },
	{ "convert_%20", PREFS_BOOL, offsetof(Config, convert_twenty) },
	{ "show_numbers_in_pl", PREFS_BOOL,
	  offsetof(Config, show_numbers_in_pl) },
	{ "snap_windows", PREFS_BOOL, offsetof(Config, snap_windows) },
	{ "save_window_positions", PREFS_BOOL,
	  offsetof(Config, save_window_position) },
	{ "dim_titlebar", PREFS_BOOL, offsetof(Config, dim_titlebar) },
	{ "get_info_on_load", PREFS_BOOL,
	  offsetof(Config, get_info_on_load) },
	{ "get_info_on_demand", PREFS_BOOL,
	  offsetof(Config, get_info_on_demand) },
	{ "eq_doublesize_linked", PREFS_BOOL,
	  offsetof(Config, eq_doublesize_linked) },
	{ "sort_jump_to_file", PREFS_BOOL,
	  offsetof(Config, sort_jump_to_file) },
	{ "use_pl_metadata", PREFS_BOOL,
	  offsetof(Config, use_pl_metadata) },
	{ "smooth_title_scroll", PREFS_BOOL,
	  offsetof(Config, smooth_title_scroll) },
	{ "use_backslash_as_dir_delimiter", PREFS_BOOL,
	  offsetof(Config, use_backslash_as_dir_delimiter) },
	{ "show_wm_decorations", PREFS_BOOL,
	  offsetof(Config, show_wm_decorations) },
	{ "pause_between_songs", PREFS_BOOL,
	  offsetof(Config, pause_between_songs) },
	{ "pause_between_songs_time", PREFS_INT,
	  offsetof(Config, pause_between_songs_time) },
	{ "snap_distance", PREFS_UINT, offsetof(Config, snap_distance) },
	{ "mouse_wheel_change", PREFS_INT, offsetof(Config, mouse_change) },
	{ "use_fontsets", PREFS_BOOL, offsetof(Config, use_fontsets) },
	{ "mainwin_use_xfont", PREFS_BOOL,
	  offsetof(Config, mainwin_use_xfont) },
	{ "playlist_font", PREFS_STRING, offsetof(Config, playlist_font) },
	{ "mainwin_font", PREFS_STRING, offsetof(Config, mainwin_font) },
	{ "generic_title_format", PREFS_STRING,
	  offsetof(Config, gentitle_format) },
	{ "eqpreset_default_file", PREFS_STRING,
	  offsetof(Config, eqpreset_default_file),
	  XMMS_DEFAULT_EQPRESET_DEFAULT_FILE },
	{ "eqpreset_extension", PREFS_STRING,
	  offsetof(Config, eqpreset_extension),
	  XMMS_DEFAULT_EQPRESET_EXTENSION }
};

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

gboolean prefs_config_get(const gchar *section, const gchar *key,
			  gchar **value)
{
	const PrefsKey *entry = find_key(section, key);

	if (!entry || !value)
		return FALSE;
	switch (entry->type)
	{
	case PREFS_BOOL:
		*value = g_strdup(*(gboolean *) field_address(entry) ?
				  "TRUE" : "FALSE");
		break;
	case PREFS_INT:
		*value = g_strdup_printf("%d", *(gint *) field_address(entry));
		break;
	case PREFS_UINT:
		*value = g_strdup_printf("%u",
					 *(guint *) field_address(entry));
		break;
	case PREFS_STRING:
		{
			gchar *field = *(gchar **) field_address(entry);

			*value = g_strdup(field ? field :
					  (entry->fallback ? entry->fallback : ""));
			break;
		}
	}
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

static void apply_live_changes(void)
{
	if (!mainwin_info || !main_sw || !equalizer_sw)
		return;

	skinnedwin_set_scale(equalizer_sw, EQUALIZER_SCALE);

	if (cfg.dim_titlebar)
	{
		mainwin_menubtn->pb_allow_draw = mainwin_focus;
		mainwin_minimize->pb_allow_draw = mainwin_focus;
		mainwin_shade->pb_allow_draw = mainwin_focus;
		mainwin_close->pb_allow_draw = mainwin_focus;
		equalizerwin_close->pb_allow_draw = equalizerwin_focus;
		playlistwin_shade->pb_allow_draw = playlistwin_focus;
		playlistwin_close->pb_allow_draw = playlistwin_focus;
	}
	else
	{
		mainwin_menubtn->pb_allow_draw = TRUE;
		mainwin_minimize->pb_allow_draw = TRUE;
		mainwin_shade->pb_allow_draw = TRUE;
		mainwin_close->pb_allow_draw = TRUE;
		equalizerwin_close->pb_allow_draw = TRUE;
		playlistwin_shade->pb_allow_draw = TRUE;
		playlistwin_close->pb_allow_draw = TRUE;
	}

	if (cfg.get_info_on_load)
		playlist_start_get_info_scan();

	if (mainwin_info->tb_timeout_tag)
	{
		textbox_set_scroll(mainwin_info, FALSE);
		textbox_set_scroll(mainwin_info, TRUE);
	}

	textbox_set_xfont(mainwin_info, cfg.mainwin_use_xfont,
			  cfg.mainwin_font);
	playlist_list_set_font(cfg.playlist_font, cfg.playlist_font_scale);
	playlistwin_update_list();
	mainwin_set_info_text();

	skinnedwin_draw(main_sw, TRUE);
	draw_playlist_window(TRUE);
	skinnedwin_draw(equalizer_sw, TRUE);
}

static gboolean flush_prefs(gpointer data)
{
	gint64 started;
	gint64 disk_started;

	(void) data;
	prefs_flush_id = 0;
	if (!prefs_dirty)
		return G_SOURCE_REMOVE;
	prefs_dirty = FALSE;
	/* Deferred work: the timer fires on the main loop after the
	 * request that changed a value, never inside the interaction. */
	started = g_get_monotonic_time();
	xmms_trace_stage("config.flush.begin", NULL);
	apply_live_changes();
	if (prefs_decorations_changed)
	{
		toggle_wm_decorations();
		prefs_decorations_changed = FALSE;
	}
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

gboolean prefs_config_set(const gchar *section, const gchar *key,
			  const gchar *value)
{
	const PrefsKey *entry = find_key(section, key);
	gboolean old_decorations = cfg.show_wm_decorations;
	gboolean changed = FALSE;

	if (!entry || !value)
		return FALSE;
	switch (entry->type)
	{
	case PREFS_BOOL:
		{
			gboolean parsed = FALSE;
			gboolean *field = field_address(entry);

			if (!parse_boolean(value, &parsed))
				return FALSE;
			changed = parsed != *field;
			if (changed)
				*field = parsed;
			break;
		}
	case PREFS_INT:
		{
			gint64 parsed = 0;
			gint *field = field_address(entry);
			gint value_int;

			if (!parse_integer(value, &parsed))
				return FALSE;
			if (g_strcmp0(entry->key,
				      "pause_between_songs_time") == 0)
				parsed = CLAMP(parsed,
					XMMS_PAUSE_MIN,
					XMMS_PAUSE_MAX);
			else if (g_strcmp0(entry->key,
					   "mouse_wheel_change") == 0)
				parsed = CLAMP(parsed,
					XMMS_MOUSE_MIN,
					XMMS_MOUSE_MAX);
			value_int = (gint) parsed;
			changed = value_int != *field;
			if (changed)
				*field = value_int;
			break;
		}
	case PREFS_UINT:
		{
			gint64 parsed = 0;
			guint *field = field_address(entry);
			guint value_uint;

			if (!parse_integer(value, &parsed) || parsed < 0)
				return FALSE;
			if (g_strcmp0(entry->key, "snap_distance") == 0)
				parsed = CLAMP(parsed,
					XMMS_SNAP_MIN,
					XMMS_SNAP_MAX);
			value_uint = (guint) parsed;
			changed = value_uint != *field;
			if (changed)
				*field = value_uint;
			break;
		}
	case PREFS_STRING:
		{
			gchar **field = field_address(entry);
			const gchar *current = *field ? *field :
				(entry->fallback ? entry->fallback : "");

			changed = g_strcmp0(current, value) != 0;
			if (changed)
			{
				g_free(*field);
				*field = g_strdup(value);
			}
			break;
		}
	}
	if (xmms_trace_enabled())
	{
		gchar detail[96];

		g_snprintf(detail, sizeof (detail), "%s=%s key=%s",
			   changed ? "changed" : "unchanged", section, key);
		xmms_trace_stage("config.set", detail);
	}
	if (!changed)
		return TRUE;

	if (old_decorations != cfg.show_wm_decorations)
		prefs_decorations_changed = TRUE;
	if (g_strcmp0(entry->key, "use_pl_metadata") == 0)
		playlist_persist_format_changed();
	schedule_flush();
	return TRUE;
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
