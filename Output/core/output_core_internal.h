#ifndef OUTPUT_CORE_INTERNAL_H
#define OUTPUT_CORE_INTERNAL_H

#include <pthread.h>

#include "output_core.h"

typedef enum
{
	OUTPUT_CORE_STOPPED,
	OUTPUT_CORE_GOING,
	OUTPUT_CORE_FAILED
} OutputCoreStatus;

struct output_core
{
	const OutputCoreOps *ops;
	void *ctx;
	const OutputCoreEffectOps *effects;
	void *effect_ctx;

	char *buffer;
	int buffer_size;
	int prebuffer_size;
	int reserve;
	int chunk_size;
	int rd_index;
	int wr_index;
	int output_time_offset;
	int published_time;
	int written_bps;
	guint64 written;
	guint64 output_bytes;

	gint status;
	gboolean transfer_pending;
	int busy_count;
	int busy_used;
	int busy_recheck;
	pthread_mutex_t state_lock;
	pthread_mutex_t pause_lock;
	pthread_cond_t state_cond;
	gboolean prebuffer;
	gboolean paused;
	gboolean do_pause;
	gboolean unpause;
	gboolean remove_prebuffer;
	gboolean realtime;

	int flush;
	gboolean flush_reset_ring;
	gboolean flush_reset_prebuffer;

	OutputCoreFormat input;
	OutputCoreFormat effect;
	OutputCoreFormat output;

	pthread_t thread;
	gboolean thread_started;

	int wake_read;
	int wake_write;
	pthread_mutex_t notify_lock;
	struct OutputCoreNotifySlot *notify;
};

static inline int output_core_ring_used_locked(output_core *core)
{
	if (core->wr_index >= core->rd_index)
		return core->wr_index - core->rd_index;
	return core->buffer_size - (core->rd_index - core->wr_index);
}

extern void (*output_core_fail_probe)(void);
extern void (*output_core_stop_probe)(void);
extern void (*output_core_wait_probe)(void);

#define PUMP_WAIT_US 10000
#define OUTPUT_CORE_WAIT_FOREVER (-1)

gboolean output_core_pump_once(output_core *core);
int output_core_ring_used(output_core *core);
void *output_core_loop(void *arg);
void output_core_ring_write(output_core *core, const void *data, int len);
gboolean output_core_pause_tick(output_core *core);
void output_core_flush_apply(output_core *core, int time, guint64 written,
			     gboolean reset_ring, gboolean reset_prebuffer);
void output_core_wake_init(output_core *core);
void output_core_wake_close(output_core *core);
void output_core_wake(output_core *core);
void output_core_notify(output_core *core);
void output_core_wake_drain(output_core *core);
gboolean output_core_wait_event(output_core *core, gint timeout_us);
gboolean output_core_retry_pending(output_core *core);
int output_core_wake_fd(output_core *core);

#endif
