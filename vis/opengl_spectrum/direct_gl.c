#include "direct_gl.h"

#include <epoxy/gl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static guint program;
static guint vbo;
static guint vao;
static gboolean use_vao;
static gboolean initialized;
static gboolean failed;
static GLint mvp_location;
static GLint position_location;
static GLint colour_location;
static gfloat vertex_data[BARS_DATA_FLOATS];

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
		g_warning("opengl spectrum shader failed: %s", log);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

static gboolean context_is_gles(void)
{
	const char *version = (const char *) glGetString(GL_VERSION);

	return version && g_str_has_prefix(version, "OpenGL ES");
}

static gboolean context_needs_core_glsl(void)
{
	const char *version = (const char *) glGetString(GL_VERSION);
	gint major = 0, minor = 0;

	if (!version || !g_ascii_isdigit(version[0]))
		return FALSE;
	if (sscanf(version, "%d.%d", &major, &minor) != 2)
		return FALSE;
	return major > 3 || (major == 3 && minor >= 2);
}

static gboolean create_program(void)
{
	static const gchar *gles_vertex =
		"#version 100\n"
		"precision mediump float;\n"
		"uniform mat4 mvp;\n"
		"attribute vec3 position;\n"
		"attribute vec3 colour;\n"
		"varying vec3 vertex_colour;\n"
		"void main() {\n"
		"  gl_Position = mvp * vec4(position, 1.0);\n"
		"  vertex_colour = colour;\n"
		"}\n";
	static const gchar *gles_fragment =
		"#version 100\n"
		"precision mediump float;\n"
		"varying vec3 vertex_colour;\n"
		"void main() {\n"
		"  gl_FragColor = vec4(vertex_colour, 1.0);\n"
		"}\n";
	static const gchar *legacy_vertex =
		"#version 120\n"
		"uniform mat4 mvp;\n"
		"attribute vec3 position;\n"
		"attribute vec3 colour;\n"
		"varying vec3 vertex_colour;\n"
		"void main() {\n"
		"  gl_Position = mvp * vec4(position, 1.0);\n"
		"  vertex_colour = colour;\n"
		"}\n";
	static const gchar *legacy_fragment =
		"#version 120\n"
		"varying vec3 vertex_colour;\n"
		"void main() {\n"
		"  gl_FragColor = vec4(vertex_colour, 1.0);\n"
		"}\n";
	static const gchar *core_vertex =
		"#version 150\n"
		"uniform mat4 mvp;\n"
		"in vec3 position;\n"
		"in vec3 colour;\n"
		"out vec3 vertex_colour;\n"
		"void main() {\n"
		"  gl_Position = mvp * vec4(position, 1.0);\n"
		"  vertex_colour = colour;\n"
		"}\n";
	static const gchar *core_fragment =
		"#version 150\n"
		"in vec3 vertex_colour;\n"
		"out vec4 fragment_colour;\n"
		"void main() {\n"
		"  fragment_colour = vec4(vertex_colour, 1.0);\n"
		"}\n";
	const gchar *vs_source = gles_vertex;
	const gchar *fs_source = gles_fragment;
	guint vs, fs;
	GLint ok = 0;

	if (!context_is_gles())
	{
		if (context_needs_core_glsl())
		{
			vs_source = core_vertex;
			fs_source = core_fragment;
		}
		else
		{
			vs_source = legacy_vertex;
			fs_source = legacy_fragment;
		}
	}
	vs = compile_shader(GL_VERTEX_SHADER, vs_source);
	fs = compile_shader(GL_FRAGMENT_SHADER, fs_source);
	if (!vs || !fs)
	{
		if (vs)
			glDeleteShader(vs);
		if (fs)
			glDeleteShader(fs);
		return FALSE;
	}
	program = glCreateProgram();
	glAttachShader(program, vs);
	glAttachShader(program, fs);
	glLinkProgram(program);
	glDeleteShader(vs);
	glDeleteShader(fs);
	glGetProgramiv(program, GL_LINK_STATUS, &ok);
	if (!ok)
	{
		GLchar log[512] = { 0 };

		glGetProgramInfoLog(program, sizeof (log), NULL, log);
		g_warning("opengl spectrum link failed: %s", log);
		return FALSE;
	}
	mvp_location = glGetUniformLocation(program, "mvp");
	position_location = glGetAttribLocation(program, "position");
	colour_location = glGetAttribLocation(program, "colour");
	return TRUE;
}

static gboolean init_direct_gl(void)
{
	if (initialized)
		return !failed;
	initialized = TRUE;
	if (!create_program())
	{
		failed = TRUE;
		return FALSE;
	}
	use_vao = !context_is_gles();
	glGenBuffers(1, &vbo);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof (vertex_data), NULL,
		     GL_DYNAMIC_DRAW);
	if (use_vao)
	{
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glEnableVertexAttribArray((GLuint) position_location);
		glEnableVertexAttribArray((GLuint) colour_location);
		glVertexAttribPointer((GLuint) position_location, 3, GL_FLOAT,
				      GL_FALSE,
				      BARS_FLOATS_PER_VERTEX * sizeof (gfloat),
				      (const void *) (uintptr_t) 0);
		glVertexAttribPointer((GLuint) colour_location, 3, GL_FLOAT,
				      GL_FALSE,
				      BARS_FLOATS_PER_VERTEX * sizeof (gfloat),
				      (const void *) (uintptr_t)
					      (3 * sizeof (gfloat)));
		glBindVertexArray(0);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	return TRUE;
}

void direct_gl_render(const gfloat heights[BARS_NUM_BANDS][BARS_NUM_BANDS],
		      gfloat x_angle, gfloat y_angle, gfloat z_angle,
		      gboolean valid)
{
	gfloat mvp[16];

	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDepthMask(GL_TRUE);
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (!valid || !init_direct_gl())
		return;
	bars_build(heights, vertex_data);
	bars_mvp(mvp, x_angle, y_angle, z_angle);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	glUseProgram(program);
	glUniformMatrix4fv(mvp_location, 1, GL_FALSE, mvp);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof (vertex_data),
			vertex_data);
	if (use_vao)
	{
		glBindVertexArray(vao);
		glDrawArrays(GL_TRIANGLES, 0, BARS_VERTEX_COUNT);
		glBindVertexArray(0);
	}
	else
	{
		glEnableVertexAttribArray((GLuint) position_location);
		glEnableVertexAttribArray((GLuint) colour_location);
		glVertexAttribPointer((GLuint) position_location, 3, GL_FLOAT,
				      GL_FALSE,
				      BARS_FLOATS_PER_VERTEX * sizeof (gfloat),
				      (const void *) (uintptr_t) 0);
		glVertexAttribPointer((GLuint) colour_location, 3, GL_FLOAT,
				      GL_FALSE,
				      BARS_FLOATS_PER_VERTEX * sizeof (gfloat),
				      (const void *) (uintptr_t)
					      (3 * sizeof (gfloat)));
		glDrawArrays(GL_TRIANGLES, 0, BARS_VERTEX_COUNT);
		glDisableVertexAttribArray((GLuint) position_location);
		glDisableVertexAttribArray((GLuint) colour_location);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glUseProgram(0);
	glDisable(GL_DEPTH_TEST);
}

void direct_gl_cleanup(void)
{
	if (!initialized)
		return;
	if (vbo)
		glDeleteBuffers(1, &vbo);
	if (vao)
		glDeleteVertexArrays(1, &vao);
	if (program)
		glDeleteProgram(program);
	vbo = 0;
	vao = 0;
	program = 0;
	initialized = FALSE;
	failed = FALSE;
}
