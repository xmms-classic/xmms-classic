#include <glib.h>
#include "playlist-model-test.h"
#include "libxmms/work.h"

typedef struct
{
	GMutex lock;
	GCond cond;
	gint entered;
	gint exited;
	gint release_count;
	gint counter;
	gint bulk_seq;
	gint normal_seq;
}
WorkPriorityState;

static gpointer block_run(gpointer data, GCancellable *cancel)
{
	WorkPriorityState *state = data;

	(void) cancel;
	g_mutex_lock(&state->lock);
	state->entered++;
	g_cond_broadcast(&state->cond);
	while (state->release_count == 0)
		g_cond_wait(&state->cond, &state->lock);
	state->release_count--;
	state->exited++;
	g_cond_broadcast(&state->cond);
	g_mutex_unlock(&state->lock);
	return NULL;
}

static gpointer mark_bulk_run(gpointer data, GCancellable *cancel)
{
	WorkPriorityState *state = data;

	(void) cancel;
	g_mutex_lock(&state->lock);
	state->bulk_seq = g_atomic_int_add(&state->counter, 1);
	state->exited++;
	g_cond_broadcast(&state->cond);
	g_mutex_unlock(&state->lock);
	return NULL;
}

static gpointer mark_normal_run(gpointer data, GCancellable *cancel)
{
	WorkPriorityState *state = data;

	(void) cancel;
	g_mutex_lock(&state->lock);
	state->normal_seq = g_atomic_int_add(&state->counter, 1);
	state->exited++;
	g_cond_broadcast(&state->cond);
	g_mutex_unlock(&state->lock);
	return NULL;
}

static void test_work_bulk_queue_priority(void)
{
	WorkPriorityState state = {0};
	XmmsWork *work = xmms_work_new(NULL);
	gint64 deadline;

	g_mutex_init(&state.lock);
	g_cond_init(&state.cond);
	state.bulk_seq = -1;
	state.normal_seq = -1;
	{
		gboolean submitted = xmms_work_submit(work,
			"test.block-a", block_run, &state, NULL,
			NULL, NULL, NULL, NULL, NULL);

		g_assert_true(submitted);
		submitted = xmms_work_submit(work,
			"test.block-b", block_run, &state, NULL,
			NULL, NULL, NULL, NULL, NULL);
		g_assert_true(submitted);
	}
	g_mutex_lock(&state.lock);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (state.entered < 2 && g_get_monotonic_time() < deadline)
		g_cond_wait_until(&state.cond, &state.lock, deadline);
	g_assert_cmpint(state.entered, ==, 2);
	g_mutex_unlock(&state.lock);

	{
		gboolean submitted = xmms_work_submit_bulk(work,
			"test.bulk", mark_bulk_run, &state, NULL,
			NULL, NULL, NULL, NULL, NULL);

		g_assert_true(submitted);
		submitted = xmms_work_submit(work,
			"test.normal", mark_normal_run, &state, NULL,
			NULL, NULL, NULL, NULL, NULL);
		g_assert_true(submitted);
	}
	g_mutex_lock(&state.lock);
	state.release_count = 1;
	g_cond_broadcast(&state.cond);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while ((state.bulk_seq < 0 || state.normal_seq < 0) &&
	       g_get_monotonic_time() < deadline)
		g_cond_wait_until(&state.cond, &state.lock, deadline);
	g_assert_cmpint(state.normal_seq, >=, 0);
	g_assert_cmpint(state.bulk_seq, >=, 0);
	g_assert_cmpint(state.normal_seq, <, state.bulk_seq);
	state.release_count = 1;
	g_cond_broadcast(&state.cond);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (state.exited < 4 && g_get_monotonic_time() < deadline)
		g_cond_wait_until(&state.cond, &state.lock, deadline);
	g_assert_cmpint(state.exited, ==, 4);
	g_mutex_unlock(&state.lock);
	xmms_work_free(work);
	xmms_work_shutdown_all();
	g_mutex_clear(&state.lock);
	g_cond_clear(&state.cond);
}

typedef struct
{
	GMutex lock;
	GCond cond;
	gint entered;
	gint exited;
	gint freed;
	gboolean release;
}
WorkLifetimeState;

static void lifetime_cancelled(GCancellable *cancel, gpointer data)
{
	WorkLifetimeState *state = data;

	(void) cancel;
	g_mutex_lock(&state->lock);
	state->release = TRUE;
	g_cond_broadcast(&state->cond);
	g_mutex_unlock(&state->lock);
}

static gpointer lifetime_run(gpointer data, GCancellable *cancel)
{
	WorkLifetimeState *state = data;

	g_mutex_lock(&state->lock);
	if (cancel)
		g_cancellable_connect(cancel, G_CALLBACK(lifetime_cancelled),
			state, NULL);
	state->entered++;
	g_cond_broadcast(&state->cond);
	while (!state->release)
		g_cond_wait(&state->cond, &state->lock);
	state->exited++;
	g_cond_broadcast(&state->cond);
	g_mutex_unlock(&state->lock);
	return NULL;
}

static void lifetime_data_free(gpointer data)
{
	WorkLifetimeState *state = data;

	g_atomic_int_inc(&state->freed);
}

static void test_work_state_lifetime(void)
{
	WorkLifetimeState state = {0};
	XmmsWork *work = xmms_work_new(NULL);
	gint64 deadline;
	gboolean submitted;
	gint freed;

	g_mutex_init(&state.lock);
	g_cond_init(&state.cond);
	submitted = xmms_work_submit(work, "test.lifetime-a",
		lifetime_run, &state, lifetime_data_free,
		NULL, NULL, NULL, NULL, NULL);
	g_assert_true(submitted);
	submitted = xmms_work_submit(work, "test.lifetime-b",
		lifetime_run, &state, lifetime_data_free,
		NULL, NULL, NULL, NULL, NULL);
	g_assert_true(submitted);
	g_mutex_lock(&state.lock);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (state.entered < 2 && g_get_monotonic_time() < deadline)
		g_cond_wait_until(&state.cond, &state.lock, deadline);
	g_assert_cmpint(state.entered, ==, 2);
	g_mutex_unlock(&state.lock);

	xmms_work_shutdown_all();
	g_assert_cmpint(state.exited, ==, 2);
	freed = g_atomic_int_get(&state.freed);
	g_assert_cmpint(freed, ==, 2);
	xmms_work_free(work);
	g_mutex_clear(&state.lock);
	g_cond_clear(&state.cond);
}

void playlist_model_work_register_tests(void)
{
	g_test_add_func("/playlist-model/work-bulk-queue-priority",
			test_work_bulk_queue_priority);
	g_test_add_func("/playlist-model/work-state-lifetime",
			test_work_state_lifetime);
}
