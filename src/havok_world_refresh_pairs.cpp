// @flags /O2 /GL-
// A change of collision filter can affect bodies that have not moved. The world rebuilds
// their collision pairs and checks every query volume against the new filter.
#include "havok_growable_array.h"

class c_havok_indexed_island_entity;
class c_havok_overlap_query_volume;

struct s_havok_refiltered_island;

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

HAVOK_GROWABLE_ARRAY(s_havok_refiltered_islands, s_havok_refiltered_island *);
struct s_havok_refiltered_volumes
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(c_havok_overlap_query_volume *)

	inline c_havok_overlap_query_volume *&operator[](int index)
	{
		return data[index];
	}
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

struct s_havok_overlap_notify_flag
{
	bool value;

	s_havok_overlap_notify_flag(bool value_)
	{
		value = value_;
	}
};

class c_havok_volume_refilter
{
public:
	void havok_world_refilter_volume_overlaps(c_havok_overlap_query_volume *object, s_havok_overlap_notify_flag notify = true);
};

class c_havok_world_pair_refresher
{
public:
	char unknown0[8];
	s_havok_refiltered_islands active_islands;
	s_havok_refiltered_islands inactive_islands;
	char unknown20[0x120 - 0x20];
	s_havok_refiltered_volumes objects;

	void havok_world_refresh_collision_pairs();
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
