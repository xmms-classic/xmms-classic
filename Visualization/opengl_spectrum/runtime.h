#ifndef OPENGL_SPECTRUM_RUNTIME_H
#define OPENGL_SPECTRUM_RUNTIME_H

#include <glib.h>

#include "xmms/plugin.h"

extern VisPlugin oglspectrum_vp;

void oglspectrum_start_display(void);
void oglspectrum_stop_display(void);
void oglspectrum_render_freq(gint16 data[2][256]);
void oglspectrum_pull_freq(void);

#endif
