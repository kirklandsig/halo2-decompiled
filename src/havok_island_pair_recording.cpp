// @flags /O2 /GL-
// When a fixed body enters or leaves the world, the recorder queues each pair change on the
// other body's island. It skips fixed partners and lists each affected island only once.
#include "pair_island_recorder.h"

// A new overlap goes into the island's pending additions.
// @retail 0x30dad0
void c_havok_pair_island_recorder::pair_added(void const *pair_input)
{
	s_havok_broadphase_collision_pair const *pair = (s_havok_broadphase_collision_pair const *)pair_input;
	s_havok_pair_collidable *tracked_collidable = (s_havok_pair_collidable *)body;
	s_havok_broadphase_pair_link *other_link =
		pair->first == static_cast<s_havok_broadphase_pair_link *>(tracked_collidable) ? pair->second : pair->first;
	s_havok_pair_owner_entity *other_entity = static_cast<s_havok_pair_collidable *>(other_link)->owner;
	if (!other_entity->fixed)
	{
		s_havok_island_pair_queue *island = other_entity->group;
		island->pairs.append_copy(*pair);
		((s_havok_affected_island_list *)&values)->add(island);
	}
}

// An overlap that ends goes into the island's removal queue.
// @retail 0x30dba0
void c_havok_pair_island_recorder::pair_removed(void const *pair_input)
{
	s_havok_broadphase_collision_pair const *pair = (s_havok_broadphase_collision_pair const *)pair_input;
	s_havok_pair_collidable *tracked_collidable = (s_havok_pair_collidable *)body;
	s_havok_broadphase_pair_link *other_link =
		pair->first == static_cast<s_havok_broadphase_pair_link *>(tracked_collidable) ? pair->second : pair->first;
	s_havok_pair_owner_entity *other_entity = static_cast<s_havok_pair_collidable *>(other_link)->owner;
	if (!other_entity->fixed)
	{
		s_havok_island_pair_queue *island = other_entity->group;
		((c_havok_island_pair_removals *)island)->havok_island_queue_pair_removal(pair);
		((s_havok_affected_island_list *)&values)->add(island);
	}
}
