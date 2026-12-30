#ifndef PLAYLIST_MODEL_TEST_H
#define PLAYLIST_MODEL_TEST_H

#include "xmms.h"

extern Config cfg;
extern gboolean fake_input_playing;
extern int fake_input_time;
extern int info_clear_calls;
extern int info_text_calls;
extern int eq_presets;
extern int song_rate, song_freq, song_nch;
extern gchar *applied_info_text;
extern GList *skinlist;

void reset_state(void);
PlaylistEntry *add_entry(const char *filename, const char *title, int length);

void playlist_model_notify_register_tests(GThread *main_thread);
void playlist_model_notify_state_register_tests(void);
void playlist_model_identity_register_tests(void);
void playlist_model_persist_register_tests(void);
void playlist_model_import_register_tests(void);
void playlist_model_import_anchor_register_tests(void);
void playlist_model_import_deferred_register_tests(void);
void playlist_model_import_search_register_tests(void);
void playlist_model_work_register_tests(void);

#endif
