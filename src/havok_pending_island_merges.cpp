// @flags /O2 /GL-
// The world drains its merge queue using each entity's current island. The first island
// survives a merge and takes over the second island's bodies. The solver processes the
// bodies of each island together.

#include "havok_collision_listeners.h"
#include "havok_island_membership.h"

struct s_havok_merge_entity
{
	char unknown0[0x44];
	void *island;
};

struct s_havok_queued_entity_pair
{
	s_havok_merge_entity *a;
	s_havok_merge_entity *b;
};

// Merges the current islands of each queued pair and clears the queue.
// It skips pairs that an earlier merge has already joined. If a merge changes the amount
// of overflow memory in use, the world marks the first island for recovery.
// @retail 0x30f6b0
void c_havok_island_merger::havok_world_flush_island_merges()
{
	for (int i = 0; i < pending_count; i++)
	{
		s_havok_queued_entity_pair *pair = &pending[i];
		void *island = pair->a->island;
		void *other = pair->b->island;
		if (island != other)
		{
			havok_island_merge_begin_tracking(island);
			havok_world_merge_islands(island, other);
			havok_island_merge_end_tracking((s_havok_island_overflow_state *)island);
		}
	}
	pending_count = 0;
}
