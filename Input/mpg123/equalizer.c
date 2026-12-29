#include "mpg123.h"
#include "xmms/eq_gain.h"

static const int mpg123_eq_bands[10] = {
	0, 4, 8, 16, 26, 78, 157, 313, 366, 418
};

static const double mpg123_eq_nominal_hz[10] = {
	31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
};

static double mpg123_eq_band_hz[10] = {
	31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
};

G_LOCK_DEFINE_STATIC(mpg123_eq_band_hz_lock);

void mpg123_eq_set_rate(int rate)
{
	double spacing;

	G_LOCK(mpg123_eq_band_hz_lock);
	if (rate <= 0)
	{
		for (int i = 0; i < 10; i++)
			mpg123_eq_band_hz[i] = mpg123_eq_nominal_hz[i];
		G_UNLOCK(mpg123_eq_band_hz_lock);
		return;
	}
	spacing = (double) rate / 1152.0;
	for (int i = 0; i < 10; i++)
	{
		int bin = mpg123_eq_bands[i];

		mpg123_eq_band_hz[i] = bin > 0 ? bin * spacing :
			spacing * 0.5;
	}
	G_UNLOCK(mpg123_eq_band_hz_lock);
}

void mpg123_eq_get_band_hz(double *out)
{
	if (!out)
		return;
	G_LOCK(mpg123_eq_band_hz_lock);
	memcpy(out, mpg123_eq_band_hz, sizeof (mpg123_eq_band_hz));
	G_UNLOCK(mpg123_eq_band_hz_lock);
}

static void init_spline(float *x, float *y, int n, float *y2)
{

	int i, k;
	float p, qn, sig, un, *u;
	u = (float *) g_malloc(n * sizeof (float));

	y2[0] = u[0] = 0.0;

	for (i = 1; i < n - 1; i++)
	{
		sig = ((float) x[i] - x[i - 1]) / ((float) x[i + 1] - x[i - 1]);
		p = sig * y2[i - 1] + 2.0;
		y2[i] = (sig - 1.0) / p;
		u[i] = (((float) y[i + 1] - y[i]) / (x[i + 1] - x[i])) -
			(((float) y[i] - y[i - 1]) / (x[i] - x[i - 1]));
		u[i] = (6.0 * u[i] / (x[i + 1] - x[i - 1]) - sig * u[i - 1]) / p;
	}
	qn = un = 0.0;

	y2[n - 1] = (un - qn * u[n - 2]) / (qn * y2[n - 2] + 1.0);
	for (k = n - 2; k >= 0; k--)
		y2[k] = y2[k] * y2[k + 1] + u[k];
	g_free(u);
}

static float eval_spline(float xa[], float ya[], float y2a[], int n, float x)
{
	int klo, khi, k;
	float h, b, a;

	klo = 0;
	khi = n - 1;
	while (khi - klo > 1)
	{
		k = (khi + klo) >> 1;
		if (xa[k] > x)
			khi = k;
		else
			klo = k;
	}
	h = xa[khi] - xa[klo];
	a = (xa[khi] - x) / h;
	b = (x - xa[klo]) / h;
	return (a * ya[klo] + b * ya[khi] + ((a * a * a - a) * y2a[klo] + (b * b * b - b) * y2a[khi])
		* (h * h) / 6.0);
}

gboolean mpg123_set_eq_db(int on, float preamp_db, const float *bands_db)
{
	float x[] =
	{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}, yf[10], val, band[10];
	gfloat preamp, bands[10];
	int i, j;

	if (!on)
	{
		mpg123_info->eq_active = FALSE;
		return TRUE;
	}
	if (!bands_db || !eq_gain_clamp_db(preamp_db, &preamp))
		return FALSE;
	for (i = 0; i < 10; i++)
		if (!eq_gain_clamp_db(bands_db[i], &bands[i]))
			return FALSE;
	mpg123_info->eq_active = TRUE;
	for (i = 0; i < 10; i++)
		band[i] = bands[i] + preamp;
	init_spline(x, band, 10, yf);
	for (i = 0; i < 9; i++)
	{
		for (j = mpg123_eq_bands[i]; j < mpg123_eq_bands[i + 1]; j++)
		{
			val = eval_spline(x, band, yf, 10,
				i + ((float) (j - mpg123_eq_bands[i]) *
				     (1.0 / (mpg123_eq_bands[i + 1] -
					     mpg123_eq_bands[i]))));
			mpg123_info->eq_mul[j] = pow(10.0, val / 20.0);
		}
	}
	for (i = mpg123_eq_bands[9]; i < 576; i++)
		mpg123_info->eq_mul[i] =
			mpg123_info->eq_mul[mpg123_eq_bands[9] - 1];
	return TRUE;
}

void mpg123_set_eq(int on, float preamp, float *b)
{
	gfloat preamp_db, bands_db[10];
	int i;

	if (!on)
	{
		mpg123_set_eq_db(FALSE, 0.0f, NULL);
		return;
	}
	if (!b || !eq_gain_legacy_to_db(preamp, &preamp_db))
		return;
	for (i = 0; i < 10; i++)
		if (!eq_gain_legacy_to_db(b[i], &bands_db[i]))
			return;
	mpg123_set_eq_db(TRUE, preamp_db, bands_db);
}
