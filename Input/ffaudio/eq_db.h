#ifndef XMMS_FFAUDIO_EQ_DB_H
#define XMMS_FFAUDIO_EQ_DB_H

#include <glib.h>

void ffaudio_store_eq(int on, gfloat preamp_db, const gfloat *bands_db);
void ffaudio_eq_set_legacy(int on, float preamp, float *bands);

#endif
