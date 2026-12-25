#include "ffaudio-http-fixture.h"
#include "ffaudio-tls-fixture.h"

#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

const char *ff_test_ca_pem(void)
{
	return ffaudio_test_ca_pem;
}

const char *ff_test_server_cert_pem(void)
{
	return ffaudio_test_server_cert_pem;
}

const char *ff_test_server_key_pem(void)
{
	return ffaudio_test_server_key_pem;
}

gchar *ff_test_write_tls_file(const char *contents, GError **error)
{
	gchar *path = NULL;
	gint fd = g_file_open_tmp("xmms-ffaudio-tls-XXXXXX", &path, error);

	if (fd < 0)
		return NULL;
	gsize length = strlen(contents);
	gboolean ok = write(fd, contents, length) == (gssize) length;

	close(fd);
	if (!ok)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_IO,
			    "cannot write TLS fixture file");
		g_unlink(path);
		g_free(path);
		return NULL;
	}
	return path;
}
