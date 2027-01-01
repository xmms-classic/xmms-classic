#ifndef XMMS_FFAUDIO_CONFIG_H
#define XMMS_FFAUDIO_CONFIG_H

#include <glib.h>

#define FFAUDIO_CONFIG_SECTION "ffaudio"
#define FFAUDIO_REPLAYGAIN_TRACK 0
#define FFAUDIO_REPLAYGAIN_ALBUM 1

typedef struct
{
	gboolean use_replaygain;
	gint replaygain_mode;
	gboolean use_anticlip;
	gboolean use_booster;
	gint http_buffer_size;
	gint http_prebuffer;
	gboolean cast_title_streaming;
	gboolean use_proxy;
	gchar *proxy_host;
	gint proxy_port;
	gboolean proxy_use_auth;
	gchar *proxy_user;
	gchar *proxy_pass;
	gboolean save_http_stream;
	gchar *save_http_path;
	gboolean tag_override;
	gboolean disable_id3v2;
	gchar *tag_format;
} FfAudioConfig;

void ff_audio_config_init(FfAudioConfig *config);
void ff_audio_config_load(FfAudioConfig *config);
void ff_audio_config_migrate(void);
gint ff_audio_config_parse_port(const gchar *text);
void ff_audio_config_save(const FfAudioConfig *config);
void ff_audio_config_clear(FfAudioConfig *config);

#endif
