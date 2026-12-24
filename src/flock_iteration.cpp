// @flags /O2 /Gr /arch:SSE
/* The update of all flocks, once per tick of the ai. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

extern s_record_pool *g_ai_flock_pool;
void flock_update(long flock_index);

struct s_flock_update_iterator
{
	byte *flock;
	s_record_pool_iterator iterator;
	long field_10;
};

__forceinline byte *flock_update_iterator_next(s_flock_update_iterator *walk)
{
	byte *next_flock = NULL;
	if (g_ai_shared_state->active)
	{
		next_flock = data_iterator_next_inlined(&walk->iterator);
		walk->flock = next_flock;
	}
	return next_flock;
}

// Updates every flock. While the ai is not active the walk finds none.
// @retail 0x293830
void flock_update_all()
{
	s_flock_update_iterator walk;
	if (g_ai_shared_state->active)
	{
		walk.iterator.data = g_ai_flock_pool;
		walk.iterator.index = NONE;
	}
	while (flock_update_iterator_next(&walk) != NULL)
		flock_update(walk.iterator.datum_index);
}
