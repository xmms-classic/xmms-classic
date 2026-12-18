#ifndef VIS_KEEP_AWAKE_H
#define VIS_KEEP_AWAKE_H

#include <glib.h>

typedef struct VisKeepAwake VisKeepAwake;

VisKeepAwake *vis_keep_awake_new(void);
void vis_keep_awake_set_active(VisKeepAwake *keep_awake, gboolean active);
void vis_keep_awake_free(VisKeepAwake *keep_awake);

#endif
