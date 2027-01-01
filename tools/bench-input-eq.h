#ifndef XMMS_BENCH_INPUT_EQ_H
#define XMMS_BENCH_INPUT_EQ_H

#include "xmms/plugin.h"

#define BENCH_EQ_BANDS 10

typedef struct
{
	gboolean enabled;
	gboolean before_play;
	gboolean applied;
	gboolean band_hz_valid;
	char interface[16];
	char curve[64];
	char units[16];
	double preamp;
	double bands[BENCH_EQ_BANDS];
	double band_hz[BENCH_EQ_BANDS];
} BenchEq;

void bench_eq_init(BenchEq *eq);
void bench_info_text(char *text);
gboolean bench_eq_option(BenchEq *eq, int argc, char **argv, int *index);
gboolean bench_eq_apply(InputPlugin *plugin, const char *module_path,
			BenchEq *eq);
void bench_eq_finish(InputPlugin *plugin, const char *module_path, BenchEq *eq);

#endif
