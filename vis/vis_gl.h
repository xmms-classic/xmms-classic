#ifndef VIS_GL_H
#define VIS_GL_H

#include <gtk/gtk.h>

typedef struct
{
	guint8 *pixels;
	guint width;
	guint height;
	guint texture;
	guint tex_width;
	guint tex_height;
	guint program;
	guint vao;
	guint vbo;
	gboolean use_vao;
	gboolean dirty;
	gboolean has_texture;
}
VisGlBuffer;

gboolean vis_gl_realized(VisGlBuffer *gl);
void vis_gl_forget_context(VisGlBuffer *gl);
void vis_gl_unrealize(VisGlBuffer *gl);
void vis_gl_upload(VisGlBuffer *gl, const guint8 *pixels, guint width,
		   guint height, guint stride);
void vis_gl_clear(VisGlBuffer *gl);
void vis_gl_draw(VisGlBuffer *gl, GdkGLContext *context);

#endif
