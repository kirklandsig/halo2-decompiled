// @flags /O2 /GL-
// The world drains its merge queue using each entity's current island. The first island
// survives a merge and takes over the second island's bodies. The solver processes the
// bodies of each island together.

#include "physlib_collision_listeners.h"
#include "physlib_island_membership.h"

struct s_physlib_merge_entity
{
	char unknown0[0x44];
	void *island;
};

struct s_physlib_queued_entity_pair
{
	s_physlib_merge_entity *a;
	s_physlib_merge_entity *b;
};

// Merges the current islands of each queued pair and clears the queue.
// It skips pairs that an earlier merge has already joined. If a merge changes the amount
// of overflow memory in use, the world marks the first island for recovery.
// @retail 0x30f6b0
void c_physlib_island_merger::physlib_world_flush_island_merges()
{
	for (int i = 0; i < pending_count; i++)
	{
		s_physlib_queued_entity_pair *pair = &pending[i];
		void *island = pair->a->island;
		void *other = pair->b->island;
		if (island != other)
		{
			physlib_island_merge_begin_tracking(island);
			physlib_world_merge_islands(island, other);
			physlib_island_merge_end_tracking((s_physlib_island_overflow_state *)island);
		}
	}
	pending_count = 0;
}
