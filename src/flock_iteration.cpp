// @flags /O2 /Gr /arch:SSE
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

extern s_record_pool *g_ai_flock_pool;
void flock_update(long arg_0);

struct s_flock_update_iterator
{
	byte *flock;
	s_record_pool_iterator iterator;
	long field_10;
};

__forceinline byte *flock_update_iterator_next(s_flock_update_iterator *arg_0)
{
	byte *local_0 = NULL;
	if (g_ai_shared_state->active)
	{
		local_0 = data_iterator_next_inlined(&arg_0->iterator);
		arg_0->flock = local_0;
	}
	return local_0;
}

// Updates every allocated flock while AI is active.
// @retail 0x293830
void flock_update_all()
{
	s_flock_update_iterator local_0;
	if (g_ai_shared_state->active)
	{
		local_0.iterator.data = g_ai_flock_pool;
		local_0.iterator.index = NONE;
	}
	while (flock_update_iterator_next(&local_0) != NULL)
		flock_update(local_0.iterator.datum_index);
}
