// @flags /O2 /Ob1 /arch:SSE /Gr
/* Requests deletion of flock members when leaving a section of the map (a structure BSP) or unloading the map.
   Leaving a BSP releases individual flocks. Unloading the map invalidates the whole pool. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "data_array.h"
#include "scenario_flocks.h"
#include "flock_cleanup.h"
#include "ai.h"
#include "object_deletion.h"
#include "record_pool.h"

struct s_flock_cleanup_iterator
{
	s_flock *flock;
	s_record_pool_iterator iterator;
	long flock_index;
};

// Returns a pointer to the creature's flock membership record, or NULL if it has no flock controller.
PRIVATE __forceinline s_flock_member *flock_get_object_membership(s_flock_object *creature)
{
	return creature->controller_type == s_flock_object::_creature_controller_flock ?
		(s_flock_member *)((byte *)creature + creature->flock_member_offset) : NULL;
}

// Starts a walk over all flocks. The walk finds none while the ai is not active.
PRIVATE __forceinline void flock_cleanup_iterator_begin(s_flock_cleanup_iterator *walk)
{
	if (g_ai_shared_state->active)
	{
		walk->iterator.data = g_ai_flock_pool;
		walk->iterator.index = NONE;
	}
}

// Returns the next flock, or NULL at the end or if the AI has stopped.
PRIVATE __forceinline s_flock *flock_cleanup_iterator_next(s_flock_cleanup_iterator *walk)
{
	walk->flock = NULL;
	if (g_ai_shared_state->active)
	{
		walk->flock = (s_flock *)data_iterator_next_inlined(&walk->iterator);
		walk->flock_index = walk->iterator.datum_index;
	}
	return walk->flock;
}

// Detaches each member in the chain and requests its deletion.
// It saves the next link before requesting deletion. Clearing the flock index keeps
// flock_on_object_deleted from trying to unlink the member from a discarded flock.
PRIVATE __forceinline void flock_delete_member_chain(long object_index)
{
	bool done = false;
	while (!done)
	{
		long deleted_object_index = object_index;
		if (deleted_object_index == NONE)
		{
			done = true;
		}
		else
		{
			s_flock_object *creature_object =
				((s_flock_object_header *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
			s_flock_member *membership = flock_get_object_membership(creature_object);
			object_index = membership ? membership->next_object_index : NONE;
			// The second lookup before detaching the member matches the original's code.
			membership = flock_get_object_membership(creature_object);
			if (membership)
				membership->flock_index = NONE;
			object_request_deletion(deleted_object_index);
		}
	}
}

// Invalidates the flock pool when the map unloads. If the AI is active, it first requests deletion
// of all flock members. The pool becomes invalid even when the AI is inactive.
// @retail 0x292e00
void flock_invalidate_map_storage()
{
	s_flock_cleanup_iterator walk;
	flock_cleanup_iterator_begin(&walk);
	while (flock_cleanup_iterator_next(&walk))
		flock_delete_member_chain(((s_flock *)g_ai_flock_pool->data)[walk.flock_index & k_record_pool_index_mask].first_member_index);
	g_ai_flock_pool->valid = false;
}

// Requests the deletion of all flock members and releases the flocks when a structure BSP is left.
// Does nothing while the AI is inactive.
// @retail 0x292f60
void flock_dispose_from_old_bsp()
{
	s_flock_cleanup_iterator walk;
	flock_cleanup_iterator_begin(&walk);
	while (flock_cleanup_iterator_next(&walk))
	{
		flock_delete_member_chain(((s_flock *)g_ai_flock_pool->data)[walk.flock_index & k_record_pool_index_mask].first_member_index);
		record_pool_release(g_ai_flock_pool, walk.flock_index);
	}
}
