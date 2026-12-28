// @flags /O2 /Gr /arch:SSE

/* Walks the flock pool once per AI tick. ai_run_tick calls this only when the AI is
   active and enabled and the game is not a distributed client (a networked client that
   leaves simulation outcomes to the host). The iterator checks activity again before
   each flock. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "flock_iteration.h"
#include "ai.h"
#include "flock_update.h"

struct s_flock;

/* A walk over the flocks in the pool. */
struct s_flock_update_iterator
{
	s_flock *flock;
	s_record_pool_iterator iterator;
	long flock_index; /* Never set here. The current index is in iterator.datum_index. */
};

// Returns the next flock, or NULL at the end or if the AI has stopped.
__forceinline s_flock *flock_update_iterator_next(s_flock_update_iterator *walk)
{
	s_flock *next_flock = NULL;
	if (g_ai_shared_state->active)
	{
		next_flock = (s_flock *)data_iterator_next_inlined(&walk->iterator);
		walk->flock = next_flock;
	}
	return next_flock;
}

// Updates each flock in the pool while the AI is active.
// If the AI is inactive, the walk ends before reading the iterator.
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
