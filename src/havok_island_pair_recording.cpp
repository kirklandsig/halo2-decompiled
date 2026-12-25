// @flags /O2 /GL-
// When a fixed body enters or leaves the world, the recorder queues each pair change on the
// other body's island. It skips fixed partners and lists each affected island only once.
#include "pair_island_recorder.h"

// A new overlap goes into the island's pending additions.
// @retail 0x30dad0
void c_havok_pair_island_recorder::slot_1(void const *input)
{
	s_havok_broadphase_collision_pair const *pair = (s_havok_broadphase_collision_pair const *)input;
	s_havok_pair_collidable *entity = (s_havok_pair_collidable *)body;
	s_havok_broadphase_pair_link *link = pair->first == static_cast<s_havok_broadphase_pair_link *>(entity) ? pair->second : pair->first;
	s_havok_pair_owner_entity *owner = static_cast<s_havok_pair_collidable *>(link)->owner;
	if (!owner->fixed)
	{
		s_havok_island_pair_queue *group = owner->group;
		group->pairs.append_copy(*pair);
		((s_havok_affected_island_list *)&values)->add(group);
	}
}

// An overlap that ends goes into the island's removal queue.
// @retail 0x30dba0
void c_havok_pair_island_recorder::slot_2(void const *input)
{
	s_havok_broadphase_collision_pair const *pair = (s_havok_broadphase_collision_pair const *)input;
	s_havok_pair_collidable *entity = (s_havok_pair_collidable *)body;
	s_havok_broadphase_pair_link *link = pair->first == static_cast<s_havok_broadphase_pair_link *>(entity) ? pair->second : pair->first;
	s_havok_pair_owner_entity *owner = static_cast<s_havok_pair_collidable *>(link)->owner;
	if (!owner->fixed)
	{
		s_havok_island_pair_queue *group = owner->group;
		((c_havok_island_pair_removals *)group)->havok_island_queue_pair_removal(pair);
		((s_havok_affected_island_list *)&values)->add(group);
	}
}
