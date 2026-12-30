#ifndef XMMS_PLAYLIST_IMPORT_TEST_SUPPORT_H
#define XMMS_PLAYLIST_IMPORT_TEST_SUPPORT_H

#include <glib.h>
#include "playlist.h"

typedef struct
{
	GString *path;
	gboolean mp3;
}
TreeFile;

void import_tree_file_free(gpointer data);
void import_tree_write_file(const gchar *root, const gchar *relative,
			    gboolean mp3, GPtrArray *files);
gchar *import_tree_make(guint count, GPtrArray **files_out);
GList *import_tree_expected_paths(GPtrArray *files);
guint import_test_playlist_length(void);
GList *import_test_playlist_filenames(void);
void import_test_assert_paths(GList *expected);
gboolean import_test_pump_until_length(guint target, gint timeout_ms);

#endif
