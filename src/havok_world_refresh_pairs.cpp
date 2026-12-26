// @flags /O2 /GL-
// A change of collision filter can affect bodies that have not moved. The world rebuilds
// their collision pairs and checks every query volume against the new filter.
#include "havok_growable_array.h"
#include "havok_volume_notifications.h"
#include "havok_world_refresh_pairs.h"

class c_havok_indexed_island_entity;

struct s_havok_refiltered_entity
{
	char unknown0[0x44];
	s_havok_refiltered_island *group;
};

HAVOK_GROWABLE_ARRAY(s_havok_refiltered_entities, s_havok_refiltered_entity *);

struct s_havok_refiltered_island
{
	char unknown0[0x28];
	bool changed;
	char unknown29[0x3c - 0x29];
	s_havok_refiltered_entities members;
};

class c_havok_entity_remover
{
public:
	void havok_broadphase_remove_entity(c_havok_indexed_island_entity *entity);
};

struct s_havok_world_entity;

class c_havok_entity_inserter
{
public:
	void havok_broadphase_insert_entity(s_havok_world_entity *member);
};

// The world removes and reinserts bodies from active and inactive islands in the broad phase to
// rebuild their pairs. It marks those islands for a connectivity check and skips the fixed island.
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
			member->group->changed = true;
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
			member->group->changed = true;
		}
	}

	// Each volume receives overlaps_changed between removals and additions, even if its query found no pairs.
	for (int k = 0; k < objects.size; k++)
	{
		((c_havok_volume_refilter *)this)->havok_world_refilter_volume_overlaps(objects[k]);
	}
}
