#include "config.h"

#include <string.h>
#include <libxmms/configfile.h>
#include "../input-config.h"

typedef struct
{
	const gchar *key;
	const gchar *section;
	const gchar *legacy_key;
} MigrationSource;

static const MigrationSource migration_sources[] = {
	{ "use_replaygain", "vorbis", "use_replaygain" },
	{ "replaygain_mode", "vorbis", "replaygain_mode" },
	{ "use_anticlip", "vorbis", "use_anticlip" },
	{ "use_booster", "vorbis", "use_booster" },
	{ "http_buffer_size", "vorbis", "http_buffer_size" },
	{ "http_buffer_size", "MPG123", "http_buffer_size" },
	{ "http_prebuffer", "vorbis", "http_prebuffer" },
	{ "http_prebuffer", "MPG123", "http_prebuffer" },
	{ "cast_title_streaming", "MPG123", "cast_title_streaming" },
	{ "use_proxy", "vorbis", "use_proxy" },
	{ "use_proxy", "MPG123", "use_proxy" },
	{ "proxy_host", "vorbis", "proxy_host" },
	{ "proxy_host", "MPG123", "proxy_host" },
	{ "proxy_port", "vorbis", "proxy_port" },
	{ "proxy_port", "MPG123", "proxy_port" },
	{ "proxy_use_auth", "vorbis", "proxy_use_auth" },
	{ "proxy_use_auth", "MPG123", "proxy_use_auth" },
	{ "proxy_user", "vorbis", "proxy_user" },
	{ "proxy_user", "MPG123", "proxy_user" },
	{ "proxy_pass", "vorbis", "proxy_pass" },
	{ "proxy_pass", "MPG123", "proxy_pass" },
	{ "save_http_stream", "vorbis", "save_http_stream" },
	{ "save_http_stream", "MPG123", "save_http_stream" },
	{ "save_http_path", "vorbis", "save_http_path" },
	{ "save_http_path", "MPG123", "save_http_path" },
	{ "tag_override", "vorbis", "tag_override" },
	{ "tag_override", "MPG123", "title_override" },
	{ "tag_format", "vorbis", "tag_format" },
	{ "tag_format", "MPG123", "id3_format" },
	{ "disable_id3v2", "MPG123", "disable_id3v2" },
};

void ff_audio_config_init(FfAudioConfig *config)
{
	memset(config, 0, sizeof *config);
	config->replaygain_mode = FFAUDIO_REPLAYGAIN_TRACK;
	config->http_buffer_size = 128;
	config->http_prebuffer = 25;
	config->cast_title_streaming = TRUE;
	config->proxy_host = g_strdup("localhost");
	config->proxy_port = 8080;
	config->save_http_path = g_strdup(g_get_home_dir());
	config->tag_format = g_strdup("%p - %t");
}

void ff_audio_config_clear(FfAudioConfig *config)
{
	g_clear_pointer(&config->proxy_host, g_free);
	g_clear_pointer(&config->proxy_user, g_free);
	g_clear_pointer(&config->proxy_pass, g_free);
	g_clear_pointer(&config->save_http_path, g_free);
	g_clear_pointer(&config->tag_format, g_free);
	memset(config, 0, sizeof *config);
}

static gboolean has_key(ConfigFile *cfg, const gchar *key)
{
	gchar *value = NULL;

	if (!xmms_cfg_read_string(cfg, FFAUDIO_CONFIG_SECTION, (gchar *) key,
				  &value))
		return FALSE;
	g_free(value);
	return TRUE;
}

static const gchar migration_marker_key[] = "legacy_migrated";

static void migrate_sources(ConfigFile *cfg)
{
	InputConfigUpdate update;
	GHashTable *pending;
	gboolean saw_legacy = FALSE;
	gboolean migrated = has_key(cfg, migration_marker_key);

	pending = g_hash_table_new(g_str_hash, g_str_equal);
	input_config_update_init(&update);
	for (gsize i = 0; i < G_N_ELEMENTS(migration_sources); i++)
	{
		const MigrationSource *source = &migration_sources[i];
		gchar *value = NULL;

		if (migrated &&
		    g_strcmp0(source->key, "disable_id3v2") != 0 &&
		    g_strcmp0(source->key, "cast_title_streaming") != 0)
			continue;
		if (!xmms_cfg_read_string(cfg, (gchar *) source->section,
					  (gchar *) source->legacy_key, &value))
			continue;
		saw_legacy = TRUE;
		if (has_key(cfg, source->key) ||
		    g_hash_table_contains(pending, source->key))
		{
			g_free(value);
			continue;
		}
		input_config_update_set_string(&update,
					       FFAUDIO_CONFIG_SECTION,
					       source->key, value);
		g_hash_table_add(pending, (gpointer) source->key);
		g_free(value);
	}
	if (saw_legacy && !migrated)
		input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
					     migration_marker_key, TRUE);
	input_config_update_apply(&update);
	g_hash_table_destroy(pending);
}

static void read_string(ConfigFile *cfg, const gchar *key, gchar **target,
			gboolean empty_as_null)
{
	gchar *value = NULL;

	if (!xmms_cfg_read_string(cfg, FFAUDIO_CONFIG_SECTION, (gchar *) key,
				  &value))
		return;
	g_free(*target);
	if (empty_as_null && !*value)
	{
		g_free(value);
		*target = NULL;
	}
	else
		*target = value;
}

void ff_audio_config_load(FfAudioConfig *config)
{
	ConfigFile *cfg;

	ff_audio_config_init(config);
	cfg = xmms_cfg_open_default_file();
	xmms_cfg_read_boolean(cfg, FFAUDIO_CONFIG_SECTION, "use_replaygain",
			      &config->use_replaygain);
	xmms_cfg_read_int(cfg, FFAUDIO_CONFIG_SECTION, "replaygain_mode",
			  &config->replaygain_mode);
	xmms_cfg_read_boolean(cfg, FFAUDIO_CONFIG_SECTION, "use_anticlip",
			      &config->use_anticlip);
	xmms_cfg_read_boolean(cfg, FFAUDIO_CONFIG_SECTION, "use_booster",
			      &config->use_booster);
	xmms_cfg_read_int(cfg, FFAUDIO_CONFIG_SECTION, "http_buffer_size",
			  &config->http_buffer_size);
	xmms_cfg_read_int(cfg, FFAUDIO_CONFIG_SECTION, "http_prebuffer",
			  &config->http_prebuffer);
	xmms_cfg_read_boolean(cfg, FFAUDIO_CONFIG_SECTION,
			      "cast_title_streaming",
			      &config->cast_title_streaming);
	xmms_cfg_read_boolean(cfg, FFAUDIO_CONFIG_SECTION, "use_proxy",
			      &config->use_proxy);
	read_string(cfg, "proxy_host", &config->proxy_host, FALSE);
	xmms_cfg_read_int(cfg, FFAUDIO_CONFIG_SECTION, "proxy_port",
			  &config->proxy_port);
	xmms_cfg_read_boolean(cfg, FFAUDIO_CONFIG_SECTION, "proxy_use_auth",
			      &config->proxy_use_auth);
	read_string(cfg, "proxy_user", &config->proxy_user, TRUE);
	read_string(cfg, "proxy_pass", &config->proxy_pass, TRUE);
	xmms_cfg_read_boolean(cfg, FFAUDIO_CONFIG_SECTION, "save_http_stream",
			      &config->save_http_stream);
	read_string(cfg, "save_http_path", &config->save_http_path, FALSE);
	xmms_cfg_read_boolean(cfg, FFAUDIO_CONFIG_SECTION, "tag_override",
			      &config->tag_override);
	read_string(cfg, "tag_format", &config->tag_format, FALSE);
	xmms_cfg_read_boolean(cfg, FFAUDIO_CONFIG_SECTION, "disable_id3v2",
			      &config->disable_id3v2);
	xmms_cfg_free(cfg);
}

/* One-time legacy migration. Only the plugin .init path calls this so
 * playback and metadata threads never write the config file. */
void ff_audio_config_migrate(void)
{
	ConfigFile *cfg = xmms_cfg_open_default_file();

	migrate_sources(cfg);
	xmms_cfg_free(cfg);
}

/* Empty or non-numeric text stores 0; numbers clamp to the 16-bit port
 * range. A zero port keeps the proxy unusable until a valid port is
 * saved. */
gint ff_audio_config_parse_port(const gchar *text)
{
	gchar *end = NULL;
	gint64 value = text && *text ? g_ascii_strtoll(text, &end, 10) : 0;

	if (!end || *end)
		return 0;
	return (gint) CLAMP(value, 0, 65535);
}

void ff_audio_config_save(const FfAudioConfig *config)
{
	InputConfigUpdate update;

	input_config_update_init(&update);
	input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
				     "use_replaygain", config->use_replaygain);
	input_config_update_set_int(&update, FFAUDIO_CONFIG_SECTION,
				    "replaygain_mode", config->replaygain_mode);
	input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
				     "use_anticlip", config->use_anticlip);
	input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
				     "use_booster", config->use_booster);
	input_config_update_set_int(&update, FFAUDIO_CONFIG_SECTION,
				    "http_buffer_size", config->http_buffer_size);
	input_config_update_set_int(&update, FFAUDIO_CONFIG_SECTION,
				    "http_prebuffer", config->http_prebuffer);
	input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
				     "cast_title_streaming",
				     config->cast_title_streaming);
	input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
				     "use_proxy", config->use_proxy);
	input_config_update_set_string(&update, FFAUDIO_CONFIG_SECTION,
				       "proxy_host",
				       config->proxy_host ? config->proxy_host :
				       "localhost");
	input_config_update_set_int(&update, FFAUDIO_CONFIG_SECTION,
				    "proxy_port", config->proxy_port);
	input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
				     "proxy_use_auth", config->proxy_use_auth);
	if (config->proxy_user && *config->proxy_user)
		input_config_update_set_string(&update, FFAUDIO_CONFIG_SECTION,
					       "proxy_user",
					       config->proxy_user);
	else
		input_config_update_remove(&update, FFAUDIO_CONFIG_SECTION,
					   "proxy_user");
	if (config->proxy_pass && *config->proxy_pass)
		input_config_update_set_string(&update, FFAUDIO_CONFIG_SECTION,
					       "proxy_pass",
					       config->proxy_pass);
	else
		input_config_update_remove(&update, FFAUDIO_CONFIG_SECTION,
					   "proxy_pass");
	input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
				     "save_http_stream", config->save_http_stream);
	input_config_update_set_string(&update, FFAUDIO_CONFIG_SECTION,
				       "save_http_path",
				       config->save_http_path ?
				       config->save_http_path : g_get_home_dir());
	input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
				     "tag_override", config->tag_override);
	input_config_update_set_bool(&update, FFAUDIO_CONFIG_SECTION,
				     "disable_id3v2", config->disable_id3v2);
	input_config_update_set_string(&update, FFAUDIO_CONFIG_SECTION,
				       "tag_format",
				       config->tag_format ? config->tag_format :
				       "%p - %t");
	input_config_update_apply(&update);
}
