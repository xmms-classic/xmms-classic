#include "network.h"

#include <string.h>
#include "../ffmpeg/stream.h"
#include "policy.h"

gboolean ffaudio_is_network_url(const char *path)
{
	const gchar *scheme = path ? g_uri_peek_scheme(path) : NULL;

	return scheme && (g_ascii_strcasecmp(scheme, "http") == 0 ||
			  g_ascii_strcasecmp(scheme, "https") == 0);
}

static gchar *url_display_name(const char *url)
{
	GError *error = NULL;
	GUri *uri = g_uri_parse(url, G_URI_FLAGS_PARSE_RELAXED, &error);

	if (!uri)
	{
		g_clear_error(&error);
		return g_strdup(url);
	}
	const gchar *path = g_uri_get_path(uri);
	const gchar *host = g_uri_get_host(uri);
	gchar *name = NULL;

	if (path && *path && strcmp(path, "/") != 0)
		name = g_path_get_basename(path);
	if (!name || !*name)
	{
		g_free(name);
		name = g_strdup(host && *host ? host : url);
	}
	g_uri_unref(uri);
	return name;
}

gboolean ffaudio_claim_url(const char *path)
{
	if (!ffaudio_is_network_url(path))
		return FALSE;
	GUri *uri = g_uri_parse(path, G_URI_FLAGS_PARSE_RELAXED, NULL);

	if (!uri)
		return FALSE;
	gboolean valid = g_uri_get_host(uri) && *g_uri_get_host(uri);

	g_uri_unref(uri);
	return valid;
}

gchar *ffaudio_url_title(const InputTags *tags, const char *url,
			 const FfAudioConfig *config)
{
	g_autofree gchar *name = url_display_name(url);

	return input_tags_title_format(
		tags, name, config->tag_override ? config->tag_format : NULL);
}

int ffaudio_open_network(const char *url, const FfAudioConfig *config,
			 FfCancel *cancel, FfAudioMetadataCallback metadata,
			 gpointer metadata_userdata, FfInput **out)
{
	FfHttpOptions options = {
		.buffer_kb = config->http_buffer_size,
		.prebuffer_percent = config->http_prebuffer,
		.disable_icy_metadata = !config->cast_title_streaming,
		.use_proxy = config->use_proxy,
		.proxy_host = config->proxy_host,
		.proxy_port = config->proxy_port,
		.proxy_use_auth = config->proxy_use_auth,
		.proxy_user = config->proxy_user,
		.proxy_pass = config->proxy_pass,
		.timeout_ms = 0,
		.ca_file = NULL,
		.dns_server = NULL,
		.metadata_callback = metadata,
		.metadata_userdata = metadata_userdata,
		.save_dir = config->save_http_stream ?
			config->save_http_path : NULL,
	};

	return ff_input_open_url(url, &ffaudio_policy, &options, cancel, out);
}
