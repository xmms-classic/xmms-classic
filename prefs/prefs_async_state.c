#include "prefs_async_state.h"

void prefs_async_state_init(PrefsAsyncState *state, GCancellable *cancel,
			    PrefsClientResultFunc done, gpointer data)
{
	state->cancel = cancel ? g_object_ref(cancel) : NULL;
	state->done = done;
	state->data = data;
	state->failed = FALSE;
	state->first_error = NULL;
}

void prefs_async_state_clear(PrefsAsyncState *state)
{
	g_clear_object(&state->cancel);
	g_clear_error(&state->first_error);
}

const GError *prefs_async_cancelled_error(void)
{
	static gsize initialized;
	static GError *cancelled;

	if (g_once_init_enter(&initialized))
	{
		cancelled = g_error_new_literal(PREFS_CLIENT_ERROR,
						PREFS_CLIENT_ERROR_CANCELLED,
						"Request cancelled");
		g_once_init_leave(&initialized, 1);
	}
	return cancelled;
}

gboolean prefs_async_state_cancelled(const PrefsAsyncState *state)
{
	return state->cancel != NULL &&
	       g_cancellable_is_cancelled(state->cancel);
}

const GError *prefs_async_state_failure(const PrefsAsyncState *state,
					const GError *error)
{
	if (prefs_async_state_cancelled(state))
		return prefs_async_cancelled_error();
	return error;
}

void prefs_async_state_record(PrefsAsyncState *state, const GError *error)
{
	if (error)
		prefs_async_state_record_failure(state, FALSE, error);
}

void prefs_async_state_record_failure(PrefsAsyncState *state, gboolean ok,
				      const GError *error)
{
	if (ok)
		return;
	state->failed = TRUE;
	if (error && !state->first_error)
		state->first_error = g_error_copy(error);
}

gboolean prefs_async_state_take_result(PrefsAsyncState *state,
				       GError **error)
{
	gboolean ok = !state->failed;

	if (error)
	{
		*error = state->first_error;
		state->first_error = NULL;
	}
	return ok;
}
