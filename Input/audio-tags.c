#include "audio-tags.h"

#include <string.h>
#include <gmodule.h>

#ifdef PLUGIN_DIR
#include "libxmms/xmms_paths.h"
#endif

typedef gboolean (*AudioTagsReadFunc)(const char *, AudioTags *);
typedef gboolean (*AudioArtworkReadFunc)(const char *, guint, guint,
					 AudioArtwork *);

static GMutex lock;
static GModule *loaded_module;
static gchar *loaded_path;
static AudioTagsReadFunc read_func;
static AudioArtworkReadFunc artwork_read_func;

static gchar *default_module_path(void)
{
#if defined(PLUGIN_DIR) || (defined(BUILD_PLUGIN_DIR) && !defined(XMMS_PORTABLE))
	gchar *path;
#endif
#if defined(PLUGIN_DIR)
	path = g_build_filename(XMMS_PLUGIN_DIR, "libxmms-audio-tags.so", NULL);
	if (path && g_file_test(path, G_FILE_TEST_IS_REGULAR))
		return path;
	g_free(path);
#endif
#if defined(BUILD_PLUGIN_DIR) && !defined(XMMS_PORTABLE)
	path = g_build_filename(BUILD_PLUGIN_DIR, "Input",
				"libxmms-audio-tags.so", NULL);
	if (g_file_test(path, G_FILE_TEST_IS_REGULAR))
		return path;
	g_free(path);
#endif
	return NULL;
}

static gboolean resolve_provider(void)
{
	const gchar *env = g_getenv("XMMS_AUDIO_TAGS_MODULE");
	g_autofree gchar *path = env ? g_strdup(env) : default_module_path();

	if (!path)
		path = g_strdup("");
	if (!loaded_path || strcmp(loaded_path, path) != 0)
	{
		g_clear_pointer(&loaded_module, g_module_close);
		g_free(loaded_path);
		loaded_path = g_strdup(path);
		read_func = NULL;
		artwork_read_func = NULL;
		if (*path)
		{
			loaded_module = g_module_open(path,
						      G_MODULE_BIND_LOCAL);
			if (loaded_module)
			{
				gpointer symbol = NULL;

				if (g_module_symbol(loaded_module,
						    "xmms_audio_tags_provider_read",
						    &symbol))
					read_func = (AudioTagsReadFunc)symbol;
				symbol = NULL;
				if (g_module_symbol(loaded_module,
						    "xmms_audio_artwork_provider_read",
						    &symbol))
					artwork_read_func =
						(AudioArtworkReadFunc)symbol;
			}
		}
	}
	return loaded_module != NULL;
}

void audio_tags_clear(AudioTags *tags)
{
	if (!tags)
		return;
	g_free(tags->artist);
	g_free(tags->title);
	g_free(tags->album);
	g_free(tags->date);
	g_free(tags->genre);
	g_free(tags->comment);
	g_free(tags->album_artist);
	g_free(tags->composer);
	memset(tags, 0, sizeof *tags);
}

gboolean audio_tags_provider_available(void)
{
	gboolean available;

	g_mutex_lock(&lock);
	available = resolve_provider() && read_func != NULL;
	g_mutex_unlock(&lock);
	return available;
}

gboolean audio_tags_read_local(const gchar *path, AudioTags *tags)
{
	gboolean result = FALSE;

	if (!tags)
		return FALSE;
	memset(tags, 0, sizeof *tags);
	if (!path || !*path)
		return FALSE;
	g_mutex_lock(&lock);
	if (resolve_provider() && read_func)
		result = read_func(path, tags);
	if (!result)
		memset(tags, 0, sizeof *tags);
	g_mutex_unlock(&lock);
	return result;
}

void audio_artwork_clear(AudioArtwork *artwork)
{
	if (!artwork)
		return;
	g_clear_pointer(&artwork->bytes, g_bytes_unref);
	memset(artwork, 0, sizeof *artwork);
}

gboolean audio_artwork_provider_available(void)
{
	gboolean available;

	g_mutex_lock(&lock);
	available = resolve_provider() && artwork_read_func != NULL;
	g_mutex_unlock(&lock);
	return available;
}

gboolean audio_artwork_read_local(const gchar *path, guint max_bytes,
				  guint max_pixels, AudioArtwork *artwork)
{
	gboolean result = FALSE;

	if (!artwork)
		return FALSE;
	memset(artwork, 0, sizeof *artwork);
	if (!path || !*path)
		return FALSE;
	if (!max_bytes || max_bytes > AUDIO_ARTWORK_MAX_BYTES)
		max_bytes = AUDIO_ARTWORK_MAX_BYTES;
	if (!max_pixels || max_pixels > AUDIO_ARTWORK_MAX_PIXELS)
		max_pixels = AUDIO_ARTWORK_MAX_PIXELS;
	g_mutex_lock(&lock);
	if (resolve_provider() && artwork_read_func)
		result = artwork_read_func(path, max_bytes, max_pixels,
					   artwork);
	if (!result || !artwork->bytes || !artwork->width || !artwork->height)
		result = FALSE;
	if (!result)
		audio_artwork_clear(artwork);
	g_mutex_unlock(&lock);
	return result;
}
