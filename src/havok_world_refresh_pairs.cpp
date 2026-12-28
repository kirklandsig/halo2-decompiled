// @flags /O2 /GL-
// A change of collision filter can affect bodies that have not moved. The world rebuilds
// their collision pairs and checks every query volume against the new filter.
#include "havok_growable_array.h"
#include "havok_volume_notifications.h"
#include "havok_world_refresh_pairs.h"
#include "havok_entity_reinsertion.h"

struct s_havok_refiltered_entity
{
	char unknown0[0x44];
	s_havok_refiltered_island *island;
};

HAVOK_GROWABLE_ARRAY(s_havok_refiltered_entities, s_havok_refiltered_entity *);

struct s_havok_refiltered_island
{
	char unknown0[0x28];
	bool needs_split_check;
	char unknown29[0x3c - 0x29];
	s_havok_refiltered_entities members;
};

// Rebuilds collision pairs and rechecks every query volume against the filter.
// The broad phase finds bodies whose bounding boxes overlap. The world removes and
// reinserts the bodies of active and inactive islands there to rebuild their pairs.
// An island is a group of bodies simulated together. Setting needs_split_check asks the world
// to check whether the bodies still form one connected group or the island should split.
// The fixed island skips this work.
// @retail 0x30f710
void c_havok_world_pair_refresher::havok_world_refresh_collision_pairs()
{
	int i;
	for (i = 0; i < active_islands.size; i++)
	{
		s_havok_refiltered_entities *members = &active_islands.data[i]->members;
		for (int j = 0; j < members->size; j++)
		{
			s_havok_refiltered_entity *member = members->data[j];
			((c_havok_entity_remover *)this)->havok_broadphase_remove_entity((c_havok_indexed_island_entity *)member);
			((c_havok_entity_inserter *)this)->havok_broadphase_insert_entity((s_havok_world_entity *)member);
			member->island->needs_split_check = true;
		}
	}
	for (i = 0; i < inactive_islands.size; i++)
	{
		s_havok_refiltered_entities *members = &inactive_islands.data[i]->members;
		for (int j = 0; j < members->size; j++)
		{
			s_havok_refiltered_entity *member = members->data[j];
			((c_havok_entity_remover *)this)->havok_broadphase_remove_entity((c_havok_indexed_island_entity *)member);
			((c_havok_entity_inserter *)this)->havok_broadphase_insert_entity((s_havok_world_entity *)member);
			member->island->needs_split_check = true;
		}
	}

	// Each volume receives empty_overlap_callback between removals and additions, even if its query found no pairs.
	for (int k = 0; k < query_volumes.size; k++)
	{
		((c_havok_volume_refilter *)this)->havok_world_refilter_volume_overlaps(query_volumes[k]);
	}
}
