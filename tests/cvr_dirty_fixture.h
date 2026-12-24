#ifndef CVR_DIRTY_FIXTURE_H
#define CVR_DIRTY_FIXTURE_H

#include "General/coverviewerxp/cvr_ui.h"

typedef struct
{
	gchar *root, *user, *data, *assets, *album, *track;
	gchar *old_user, *old_data;
} DirtyFixture;

DirtyFixture *dirty_fixture_new(void);
void dirty_fixture_free(DirtyFixture *f);
CvrState *dirty_state_new(DirtyFixture *f);
void dirty_state_free(CvrState *st);

#endif
