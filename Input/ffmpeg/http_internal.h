#ifndef XMMS_FFMPEG_HTTP_INTERNAL_H
#define XMMS_FFMPEG_HTTP_INTERNAL_H

#include "stream.h"
#include "io.h"

#include <errno.h>
#include <string.h>
#include <libavutil/error.h>

#define HTTP_HEADER_LIMIT (64 * 1024)
#define HTTP_MAX_REDIRECTS 5
#define HTTP_DEFAULT_TIMEOUT_MS 15000
#define HTTP_ATTEMPTS 2
#define HTTP_RECONNECT_LIMIT 2
#define ICY_METAINT_MAX (1024 * 1024)
#define ICY_META_MAX 4080
#define ICY_TITLE_MAX 1024

typedef enum
{
	CHUNK_SIZE,
	CHUNK_DATA,
	CHUNK_CRLF,
	CHUNK_TRAILER,
	CHUNK_DONE,
} ChunkState;

typedef struct
{
	int status;
	gchar *location;
	gboolean chunked;
	gint64 content_length;
	gint64 range_start;
	gint64 range_total;
	gint64 icy_metaint;
	gchar *icy_name;
} ResponseInfo;

struct FfHttpStream
{
	FfIoBase base;
	FfHttpOptions options;
	gchar *proxy_host;
	gchar *proxy_user;
	gchar *proxy_pass;
	gchar *ca_file;
	gchar *dns_server;
	gchar *url;
	FfNetConn *conn;
	guint8 *buffer;
	gsize capacity, begin, end;
	gint64 buffer_offset;
	guint8 raw[8192];
	gsize raw_pos, raw_len;
	guint8 *header;
	gsize header_len;
	gboolean chunked;
	ChunkState chunk_state;
	guint64 chunk_left;
	gint64 content_length;
	gint64 total_length;
	gint64 body_remaining;
	gboolean response_done;
	gboolean clean_eof;
	gint error;
	gint64 position;
	gsize prebuffer;
	gboolean icy_seen;
	gint save_fd;
	gint64 save_offset;
	gchar *save_path;
	gint64 icy_metaint;
	guint64 icy_audio_left;
	guint8 icy_meta[ICY_META_MAX + 1];
	gsize icy_meta_len, icy_meta_pos;
	gchar *icy_name;
	gchar *icy_title;
	guint reconnect_attempts;
};


gint64 http_timeout_us(const FfHttpStream *stream);
void http_reset_connection(FfHttpStream *stream);
void http_reset_response(FfHttpStream *stream);
gsize http_available(const FfHttpStream *stream);
gsize http_buffer_space(FfHttpStream *stream);
int http_raw_fill(FfHttpStream *stream, gint64 deadline);
int http_raw_get(FfHttpStream *stream, gint64 deadline, guint8 *byte);
int http_read_response_headers(FfHttpStream *stream, gint64 deadline,
			       ResponseInfo *info);
void http_free_response_info(ResponseInfo *info);
gboolean http_uri_supported(GUri *uri);
int http_open_request(FfHttpStream *stream, GUri *uri, gint64 deadline,
		      gint64 range_start, ResponseInfo *info,
		      gboolean *got_headers);
int http_pump_body(FfHttpStream *stream, gint64 deadline);
int http_discard_body(FfHttpStream *stream, gint64 discard, gint64 deadline);
int http_finish_open_response(FfHttpStream *stream, GUri *uri,
			      ResponseInfo *info, gint64 deadline,
			      gint64 range_start, gboolean prebuffer);
void http_save_open(FfHttpStream *stream, const char *dir);
void http_save_audio(FfHttpStream *stream, const guint8 *src, gsize length);
void http_save_close(FfHttpStream *stream, gboolean remove);
void http_icy_reset(FfHttpStream *stream);
void http_icy_set_title(FfHttpStream *stream, const gchar *title);
gchar *http_icy_clean_text(const gchar *src, gsize length);
gsize http_icy_append(FfHttpStream *stream, const guint8 *src,
		      gsize length);

#endif
