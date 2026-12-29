// @flags /O2 /GL-
// A change of collision filter can affect bodies that have not moved. The world rebuilds
// their collision pairs and checks every query volume against the new filter.
#include "physlib_growable_array.h"
#include "physlib_volume_notifications.h"
#include "physlib_world_refresh_pairs.h"
#include "physlib_entity_reinsertion.h"

struct s_physlib_refiltered_entity
{
	char unknown0[0x44];
	s_physlib_refiltered_island *island;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_refiltered_entities, s_physlib_refiltered_entity *);

struct s_physlib_refiltered_island
{
	char unknown0[0x28];
	bool needs_split_check;
	char unknown29[0x3c - 0x29];
	s_physlib_refiltered_entities members;
};

// Rebuilds collision pairs and rechecks every query volume against the filter.
// The broad phase finds bodies whose bounding boxes overlap. The world removes and
// reinserts the bodies of active and inactive islands there to rebuild their pairs.
// An island is a group of bodies simulated together. Setting needs_split_check asks the world
// to check whether the bodies still form one connected group or the island should split.
// The fixed island skips this work.
// @retail 0x30f710
void c_physlib_world_pair_refresher::physlib_world_refresh_collision_pairs()
{
	int i;
	for (i = 0; i < active_islands.size; i++)
	{
		s_physlib_refiltered_entities *members = &active_islands.data[i]->members;
		for (int j = 0; j < members->size; j++)
		{
			s_physlib_refiltered_entity *member = members->data[j];
			((c_physlib_entity_remover *)this)->physlib_broadphase_remove_entity((c_physlib_indexed_island_entity *)member);
			((c_physlib_entity_inserter *)this)->physlib_broadphase_insert_entity((s_physlib_world_entity *)member);
			member->island->needs_split_check = true;
		}
	}
	for (i = 0; i < inactive_islands.size; i++)
	{
		s_physlib_refiltered_entities *members = &inactive_islands.data[i]->members;
		for (int j = 0; j < members->size; j++)
		{
			s_physlib_refiltered_entity *member = members->data[j];
			((c_physlib_entity_remover *)this)->physlib_broadphase_remove_entity((c_physlib_indexed_island_entity *)member);
			((c_physlib_entity_inserter *)this)->physlib_broadphase_insert_entity((s_physlib_world_entity *)member);
			member->island->needs_split_check = true;
		}
	}

	// Each volume receives on_overlap_refilter between removals and additions, even if its query found no pairs.
	for (int k = 0; k < query_volumes.size; k++)
	{
		((c_physlib_volume_refilter *)this)->physlib_world_refilter_volume_overlaps(query_volumes[k]);
	}
}
