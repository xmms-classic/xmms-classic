#include "bars.h"

#include <math.h>
#include <string.h>

static void put_vertex(gfloat **out, gfloat x, gfloat y, gfloat z,
		       gfloat r, gfloat g, gfloat b)
{
	gfloat *v = *out;

	v[0] = x;
	v[1] = y;
	v[2] = z;
	v[3] = r;
	v[4] = g;
	v[5] = b;
	*out = v + BARS_FLOATS_PER_VERTEX;
}

static void put_rect(gfloat **out, gfloat x1, gfloat y1, gfloat z1,
		     gfloat x2, gfloat y2, gfloat z2, gfloat r,
		     gfloat g, gfloat b)
{
	if (y1 == y2)
	{
		put_vertex(out, x1, y1, z1, r, g, b);
		put_vertex(out, x2, y1, z1, r, g, b);
		put_vertex(out, x2, y2, z2, r, g, b);
		put_vertex(out, x2, y2, z2, r, g, b);
		put_vertex(out, x1, y2, z2, r, g, b);
		put_vertex(out, x1, y1, z1, r, g, b);
	}
	else
	{
		put_vertex(out, x1, y1, z1, r, g, b);
		put_vertex(out, x2, y1, z2, r, g, b);
		put_vertex(out, x2, y2, z2, r, g, b);
		put_vertex(out, x2, y2, z2, r, g, b);
		put_vertex(out, x1, y2, z1, r, g, b);
		put_vertex(out, x1, y1, z1, r, g, b);
	}
}

static void put_bar(gfloat **out, gfloat x, gfloat z, gfloat height,
		    gfloat r, gfloat g, gfloat b)
{
	gfloat w = 0.1f;

	put_rect(out, x, height, z, x + w, height, z + w, r, g, b);
	put_rect(out, x, 0.0f, z, x + w, 0.0f, z + w, r, g, b);
	put_rect(out, x, 0.0f, z + w, x + w, height, z + w,
		 0.5f * r, 0.5f * g, 0.5f * b);
	put_rect(out, x, 0.0f, z, x + w, height, z,
		 0.5f * r, 0.5f * g, 0.5f * b);
	put_rect(out, x, 0.0f, z, x, height, z + w,
		 0.25f * r, 0.25f * g, 0.25f * b);
	put_rect(out, x + w, 0.0f, z, x + w, height, z + w,
		 0.25f * r, 0.25f * g, 0.25f * b);
}

void bars_build(const gfloat heights[BARS_NUM_BANDS][BARS_NUM_BANDS],
		gfloat *out)
{
	gint x, y;

	for (y = 0; y < BARS_NUM_BANDS; y++)
	{
		gfloat z_offset = -1.6f + ((BARS_NUM_BANDS - 1 - y) * 0.2f);
		gfloat blue_base = y * (1.0f / (BARS_NUM_BANDS - 1));
		gfloat red_base = 1.0f - blue_base;

		for (x = 0; x < BARS_NUM_BANDS; x++)
		{
			gfloat x_offset = -1.6f + (x * 0.2f);
			gfloat red = red_base -
				(x * (red_base / (BARS_NUM_BANDS - 1)));
			gfloat green = x * (1.0f / (BARS_NUM_BANDS - 1));

			put_bar(&out, x_offset, z_offset, heights[y][x],
				red, green, blue_base);
		}
	}
}

static void mat_identity(gfloat *m)
{
	memset(m, 0, 16 * sizeof (gfloat));
	m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static void mat_mul(gfloat *out, const gfloat *a, const gfloat *b)
{
	gfloat r[16];
	gint col, row, k;

	for (col = 0; col < 4; col++)
		for (row = 0; row < 4; row++)
		{
			gfloat sum = 0.0f;

			for (k = 0; k < 4; k++)
				sum += a[k * 4 + row] * b[col * 4 + k];
			r[col * 4 + row] = sum;
		}
	memcpy(out, r, sizeof (r));
}

static void mat_perspective(gfloat *m)
{
	const gfloat near = 1.5f, far = 10.0f;
	gfloat f = 1.0f / (far - near);

	mat_identity(m);
	m[0] = m[5] = 2.0f * near / 2.0f;
	m[10] = -(far + near) * f;
	m[11] = -1.0f;
	m[14] = -2.0f * far * near * f;
	m[15] = 0.0f;
}

static void mat_translate(gfloat *m, gfloat x, gfloat y, gfloat z)
{
	mat_identity(m);
	m[12] = x;
	m[13] = y;
	m[14] = z;
}

static void mat_rotate_x(gfloat *m, gfloat degrees)
{
	gfloat rad = degrees * (G_PI / 180.0f);
	gfloat c = cosf(rad), s = sinf(rad);

	mat_identity(m);
	m[5] = c;
	m[6] = s;
	m[9] = -s;
	m[10] = c;
}

static void mat_rotate_y(gfloat *m, gfloat degrees)
{
	gfloat rad = degrees * (G_PI / 180.0f);
	gfloat c = cosf(rad), s = sinf(rad);

	mat_identity(m);
	m[0] = c;
	m[2] = -s;
	m[8] = s;
	m[10] = c;
}

static void mat_rotate_z(gfloat *m, gfloat degrees)
{
	gfloat rad = degrees * (G_PI / 180.0f);
	gfloat c = cosf(rad), s = sinf(rad);

	mat_identity(m);
	m[0] = c;
	m[1] = s;
	m[4] = -s;
	m[5] = c;
}

void bars_mvp(gfloat *out, gfloat x_angle, gfloat y_angle,
	      gfloat z_angle)
{
	gfloat m[16], t[16];

	mat_perspective(out);
	mat_translate(m, 0.0f, -0.5f, -5.0f);
	mat_mul(out, out, m);
	mat_rotate_x(m, x_angle);
	mat_mul(out, out, m);
	mat_rotate_y(m, y_angle);
	mat_mul(out, out, m);
	mat_rotate_z(t, z_angle);
	mat_mul(out, out, t);
}
