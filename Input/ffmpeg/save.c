#include "http_internal.h"

#include <fcntl.h>
#include <glib/gstdio.h>
#include <unistd.h>

static gchar *save_basename(const char *url)
{
	GUri *uri = g_uri_parse(url, G_URI_FLAGS_ENCODED_PATH |
				G_URI_FLAGS_ENCODED_QUERY, NULL);
	g_autofree gchar *raw = NULL;

	if (uri)
	{
		const gchar *path = g_uri_get_path(uri);
		const gchar *host = g_uri_get_host(uri);

		if (path && *path && g_strcmp0(path, "/") != 0)
			raw = g_path_get_basename(path);
		if (!raw || !*raw || g_strcmp0(raw, "/") == 0)
		{
			g_clear_pointer(&raw, g_free);
			raw = g_strdup(host && *host ? host : "stream");
		}
		g_uri_unref(uri);
	}
	else
		raw = g_strdup("stream");
	GString *name = g_string_new(NULL);

	for (const guchar *p = (const guchar *)(raw ? raw : "stream");
	     *p; p++)
		g_string_append_c(name, g_ascii_isalnum(*p) || *p == '.' ||
				  *p == '-' || *p == '_' ? (gchar)*p : '_');
	if (name->len == 0 || g_str_has_prefix(name->str, "."))
		g_string_prepend(name, "stream_");
	if (!strchr(name->str, '.'))
		g_string_append(name, ".stream");
	return g_string_free(name, FALSE);
}

void http_save_open(FfHttpStream *stream, const char *dir)
{
	g_autofree gchar *name = save_basename(stream->url);
	gchar *dot = strrchr(name, '.');
	gsize stem = dot && dot != name ? (gsize)(dot - name) : strlen(name);
	const gchar *suffix = dot && dot != name ? dot : "";

	for (guint attempt = 0; attempt < 100000; attempt++)
	{
		g_autofree gchar *candidate = attempt == 0 ?
			g_strdup(name) :
			g_strdup_printf("%.*s-%u%s", (int)stem, name,
					attempt, suffix);
		g_autofree gchar *path = g_build_filename(dir, candidate,
							  NULL);
		int fd = g_open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
				0666);

		if (fd >= 0)
		{
			stream->save_fd = fd;
			stream->save_path = g_steal_pointer(&path);
			return;
		}
		if (errno != EEXIST)
		{
			g_warning("could not save stream to %s: %s", path,
				  g_strerror(errno));
			return;
		}
	}
}

void http_save_audio(FfHttpStream *stream, const guint8 *src, gsize length)
{
	if (stream->save_fd < 0)
		return;
	while (length)
	{
		ssize_t wrote = write(stream->save_fd, src, length);

		if (wrote <= 0)
		{
			g_warning("could not write saved stream %s: %s",
				  stream->save_path, g_strerror(errno));
			close(stream->save_fd);
			stream->save_fd = -1;
			return;
		}
		stream->save_offset += wrote;
		src += wrote;
		length -= (gsize)wrote;
	}
}

void http_save_close(FfHttpStream *stream, gboolean remove)
{
	if (stream->save_fd >= 0)
		close(stream->save_fd);
	stream->save_fd = -1;
	if (remove && stream->save_path)
		g_unlink(stream->save_path);
	g_clear_pointer(&stream->save_path, g_free);
}
