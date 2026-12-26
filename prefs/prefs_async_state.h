#ifndef XMMS_PREFS_ASYNC_STATE_H
#define XMMS_PREFS_ASYNC_STATE_H

#include "prefs_client.h"

typedef struct
{
	GCancellable *cancel;
	PrefsClientResultFunc done;
	gpointer data;
	gboolean failed;
	GError *first_error;
} PrefsAsyncState;

void prefs_async_state_init(PrefsAsyncState *state, GCancellable *cancel,
			    PrefsClientResultFunc done, gpointer data);
void prefs_async_state_clear(PrefsAsyncState *state);
const GError *prefs_async_cancelled_error(void);
gboolean prefs_async_state_cancelled(const PrefsAsyncState *state);
const GError *prefs_async_state_failure(const PrefsAsyncState *state,
					const GError *error);
void prefs_async_state_record(PrefsAsyncState *state, const GError *error);
void prefs_async_state_record_failure(PrefsAsyncState *state, gboolean ok,
				      const GError *error);
gboolean prefs_async_state_take_result(PrefsAsyncState *state,
				       GError **error);

#endif
