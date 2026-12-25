#include "vis_gl.h"

#include <epoxy/gl.h>
#include <stdint.h>
#include <string.h>

#include "libxmms/trace.h"

static guint compile_shader(guint type, const gchar *source)
{
	guint shader = glCreateShader(type);
	GLint ok = 0;

	glShaderSource(shader, 1, (const GLchar * const *) &source, NULL);
	glCompileShader(shader);
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (!ok)
	{
		GLchar log[512] = { 0 };

		glGetShaderInfoLog(shader, sizeof (log), NULL, log);
		g_warning("vis shader compile failed: %s", log);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

static gboolean desktop_core_context(GdkGLContext *context)
{
	return gdk_gl_context_get_api(context) == GDK_GL_API_GL &&
	       !gdk_gl_context_is_legacy(context);
}

static gboolean init_gl(VisGlBuffer *gl, GdkGLContext *context)
{
	static const gchar *legacy_vertex =
		"#version 100\n"
		"precision mediump float;\n"
		"attribute vec2 position;\n"
		"attribute vec2 texcoord;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_Position = vec4(position, 0.0, 1.0);\n"
		"  uv = texcoord;\n"
		"}\n";
	static const gchar *legacy_fragment =
		"#version 100\n"
		"precision mediump float;\n"
		"uniform sampler2D frame;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_FragColor = texture2D(frame, uv);\n"
		"}\n";
	static const gchar *desktop_vertex =
		"#version 120\n"
		"attribute vec2 position;\n"
		"attribute vec2 texcoord;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_Position = vec4(position, 0.0, 1.0);\n"
		"  uv = texcoord;\n"
		"}\n";
	static const gchar *desktop_fragment =
		"#version 120\n"
		"uniform sampler2D frame;\n"
		"varying vec2 uv;\n"
		"void main() {\n"
		"  gl_FragColor = texture2D(frame, uv);\n"
		"}\n";
	static const gchar *core_vertex =
		"#version 150\n"
		"in vec2 position;\n"
		"in vec2 texcoord;\n"
		"out vec2 uv;\n"
		"void main() {\n"
		"  gl_Position = vec4(position, 0.0, 1.0);\n"
		"  uv = texcoord;\n"
		"}\n";
	static const gchar *core_fragment =
		"#version 150\n"
		"uniform sampler2D frame;\n"
		"in vec2 uv;\n"
		"out vec4 colour;\n"
		"void main() {\n"
		"  colour = texture(frame, uv);\n"
		"}\n";
	const gchar *vertex_source = legacy_vertex;
	const gchar *fragment_source = legacy_fragment;
	guint vs;
	guint fs;
	GLint ok = 0;

	if (gdk_gl_context_get_api(context) == GDK_GL_API_GL)
	{
		if (desktop_core_context(context))
		{
			vertex_source = core_vertex;
			fragment_source = core_fragment;
		}
		else
		{
			vertex_source = desktop_vertex;
			fragment_source = desktop_fragment;
		}
	}
	vs = compile_shader(GL_VERTEX_SHADER, vertex_source);
	fs = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
	if (!vs || !fs)
	{
		if (vs)
			glDeleteShader(vs);
		if (fs)
			glDeleteShader(fs);
		return FALSE;
	}
	gl->program = glCreateProgram();
	glAttachShader(gl->program, vs);
	glAttachShader(gl->program, fs);
	glLinkProgram(gl->program);
	glDeleteShader(vs);
	glDeleteShader(fs);
	glGetProgramiv(gl->program, GL_LINK_STATUS, &ok);
	if (!ok)
	{
		GLchar log[512] = { 0 };

		glGetProgramInfoLog(gl->program, sizeof (log), NULL, log);
		g_warning("vis shader link failed: %s", log);
		glDeleteProgram(gl->program);
		gl->program = 0;
		return FALSE;
	}
	glGenTextures(1, &gl->texture);
	glBindTexture(GL_TEXTURE_2D, gl->texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	gl->use_vao = desktop_core_context(context);
	if (gl->use_vao)
	{
		static const GLfloat vertices[] = {
			-1.0f, -1.0f, 0.0f, 1.0f,
			 1.0f, -1.0f, 1.0f, 1.0f,
			-1.0f,  1.0f, 0.0f, 0.0f,
			 1.0f,  1.0f, 1.0f, 0.0f,
		};
		GLint position_location =
			glGetAttribLocation(gl->program, "position");
		GLint texcoord_location =
			glGetAttribLocation(gl->program, "texcoord");

		glGenVertexArrays(1, &gl->vao);
		glBindVertexArray(gl->vao);
		glGenBuffers(1, &gl->vbo);
		glBindBuffer(GL_ARRAY_BUFFER, gl->vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof (vertices), vertices,
			     GL_STATIC_DRAW);
		glEnableVertexAttribArray((GLuint) position_location);
		glEnableVertexAttribArray((GLuint) texcoord_location);
		glVertexAttribPointer((GLuint) position_location, 2, GL_FLOAT,
				      GL_FALSE, 4 * sizeof (GLfloat),
				      (const void *) (uintptr_t) 0);
		glVertexAttribPointer((GLuint) texcoord_location, 2, GL_FLOAT,
				      GL_FALSE, 4 * sizeof (GLfloat),
				      (const void *) (uintptr_t)
					      (2 * sizeof (GLfloat)));
	}
	/* First composite program load, kept apart from frame stages. */
	xmms_trace_stage("vis.gl.shader", "program=composite");
	return TRUE;
}

gboolean vis_gl_realized(VisGlBuffer *gl)
{
	return gl->vbo || gl->vao || gl->texture || gl->program;
}

void vis_gl_forget_context(VisGlBuffer *gl)
{
	gl->program = 0;
	gl->texture = 0;
	gl->vao = 0;
	gl->vbo = 0;
	gl->has_texture = FALSE;
	gl->dirty = gl->pixels != NULL;
}

void vis_gl_unrealize(VisGlBuffer *gl)
{
	if (gl->vbo)
		glDeleteBuffers(1, &gl->vbo);
	if (gl->vao)
		glDeleteVertexArrays(1, &gl->vao);
	if (gl->texture)
		glDeleteTextures(1, &gl->texture);
	if (gl->program)
		glDeleteProgram(gl->program);
	gl->vbo = 0;
	gl->vao = 0;
	gl->texture = 0;
	gl->program = 0;
	gl->has_texture = FALSE;
}

void vis_gl_upload(VisGlBuffer *gl, const guint8 *pixels, guint width,
		   guint height, guint stride)
{
	guint packed_stride = width * 4;
	guint row;
	gsize size;

	if (gl->width != width || gl->height != height)
	{
		g_free(gl->pixels);
		gl->pixels = g_malloc((gsize) packed_stride * height);
		if (!gl->pixels)
		{
			gl->width = 0;
			gl->height = 0;
			return;
		}
		gl->width = width;
		gl->height = height;
	}
	size = (gsize) packed_stride * height;
	if (stride == packed_stride)
		memcpy(gl->pixels, pixels, size);
	else
	{
		for (row = 0; row < height; row++)
			memcpy(gl->pixels + row * packed_stride,
			       pixels + row * stride, packed_stride);
	}
	gl->dirty = TRUE;
	/* Texture updates are traced apart from the frame-interval
	 * stages so sustained pacing stays separable from upload cost. */
	xmms_trace_stage("vis.gl.copy", NULL);
}

void vis_gl_clear(VisGlBuffer *gl)
{
	g_free(gl->pixels);
	gl->pixels = NULL;
	gl->width = 0;
	gl->height = 0;
	gl->tex_width = 0;
	gl->tex_height = 0;
	gl->dirty = FALSE;
	gl->has_texture = FALSE;
}

void vis_gl_draw(VisGlBuffer *gl, GdkGLContext *context)
{
	static const GLfloat vertices[] = {
		-1.0f, -1.0f, 0.0f, 1.0f,
		 1.0f, -1.0f, 1.0f, 1.0f,
		-1.0f,  1.0f, 0.0f, 0.0f,
		 1.0f,  1.0f, 1.0f, 0.0f,
	};
	GLint position_location;
	GLint texcoord_location;

	if (!gl->pixels)
		return;
	if (!gl->program && !init_gl(gl, context))
		return;
	glBindTexture(GL_TEXTURE_2D, gl->texture);
	if (gl->dirty)
	{
		gint64 start = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
		if (!gl->has_texture ||
		    gl->tex_width != gl->width ||
		    gl->tex_height != gl->height)
		{
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
				     (GLsizei) gl->width,
				     (GLsizei) gl->height, 0,
				     GL_RGBA, GL_UNSIGNED_BYTE,
				     gl->pixels);
			gl->has_texture = TRUE;
			gl->tex_width = gl->width;
			gl->tex_height = gl->height;
		}
		else
		{
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
					(GLsizei) gl->width,
					(GLsizei) gl->height,
					GL_RGBA, GL_UNSIGNED_BYTE,
					gl->pixels);
		}
		xmms_trace_stage_waited("vis.gl.texture", start);
		gl->dirty = FALSE;
	}
	if (!gl->has_texture)
		return;
	glUseProgram(gl->program);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, gl->texture);
	glUniform1i(glGetUniformLocation(gl->program, "frame"), 0);
	if (gl->use_vao)
	{
		glBindVertexArray(gl->vao);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glBindVertexArray(0);
	}
	else
	{
		position_location =
			glGetAttribLocation(gl->program, "position");
		texcoord_location =
			glGetAttribLocation(gl->program, "texcoord");
		glEnableVertexAttribArray((GLuint) position_location);
		glEnableVertexAttribArray((GLuint) texcoord_location);
		glVertexAttribPointer((GLuint) position_location, 2, GL_FLOAT,
				      GL_FALSE, 4 * sizeof (GLfloat),
				      vertices);
		glVertexAttribPointer((GLuint) texcoord_location, 2, GL_FLOAT,
				      GL_FALSE, 4 * sizeof (GLfloat),
				      vertices + 2);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glDisableVertexAttribArray((GLuint) position_location);
		glDisableVertexAttribArray((GLuint) texcoord_location);
	}
	glUseProgram(0);
}
