// @flags /O2 /GL-
// When a fixed body enters or leaves the world, the recorder queues each pair change on the
// other body's island, the group of bodies the solver processes together. The recorder skips fixed
// partners and lists each affected island only once.
#include "pair_island_recorder.h"

// body points to the fixed body's collidable, the part that holds its collision shape and pair link.
// The recorder view supplies add(), which checks the list for duplicates.
// Either endpoint can belong to the fixed body. Both callbacks spell out the selection
// of the other endpoint to preserve the original order of operations.

// Queues the new overlap on the other body's island and records that island for an update.
// Skips the pair if the other body is fixed.
// @retail 0x30dad0
void c_physlib_pair_island_recorder::pair_added(void const *pair_input)
{
	s_physlib_broadphase_collision_pair const *pair = (s_physlib_broadphase_collision_pair const *)pair_input;
	s_physlib_pair_collidable *tracked_collidable = static_cast<s_physlib_pair_collidable *>(body);
	s_physlib_broadphase_pair_link *other_link =
		pair->first == static_cast<s_physlib_broadphase_pair_link *>(tracked_collidable) ? pair->second : pair->first;
	s_physlib_pair_owner_entity *other_entity = static_cast<s_physlib_pair_collidable *>(other_link)->owner;
	if (!other_entity->fixed)
	{
		s_physlib_island_pair_queue *island = other_entity->island;
		island->pairs.append_copy(*pair);
		((c_physlib_pair_recorder_view *)this)->islands.add(island);
	}
}

// Queues the ended overlap for removal on the other body's island and records that island for an update.
// Skips the pair if the other body is fixed.
// @retail 0x30dba0
void c_physlib_pair_island_recorder::pair_removed(void const *pair_input)
{
	s_physlib_broadphase_collision_pair const *pair = (s_physlib_broadphase_collision_pair const *)pair_input;
	s_physlib_pair_collidable *tracked_collidable = static_cast<s_physlib_pair_collidable *>(body);
	s_physlib_broadphase_pair_link *other_link =
		pair->first == static_cast<s_physlib_broadphase_pair_link *>(tracked_collidable) ? pair->second : pair->first;
	s_physlib_pair_owner_entity *other_entity = static_cast<s_physlib_pair_collidable *>(other_link)->owner;
	if (!other_entity->fixed)
	{
		s_physlib_island_pair_queue *island = other_entity->island;
		// The removal queue follows the addition queue in the same island.
		((c_physlib_island_pair_removals *)island)->physlib_island_queue_pair_removal(pair);
		((c_physlib_pair_recorder_view *)this)->islands.add(island);
	}
}
