// @flags /O2 /GL- /GX
// The physics world assigns each new entity to a simulation island. Fixed entities share the fixed
// island. Other entities either get their own island or share the first active island.
#include "havok_growable_array.h"
#include "havok_simulation_island.h"

HAVOK_GROWABLE_ARRAY(s_havok_active_island_array, c_havok_simulation_island *);

class c_havok_entity_inserter;

// The entity as the assignment sees it: with its world.
#define s_havok_assigned_entity_view s_havok_world_entity
struct s_havok_assigned_entity_view
{
	char unknown0[8];
	c_havok_entity_inserter *owner;
	char unknown0c[0x40 - 0xc];
	bool fixed;
};
#undef s_havok_assigned_entity_view

// This view of c_havok_entity_inserter in havok_entity_reinsertion.h has the active islands and the fixed one.
#define c_havok_island_assignment_view c_havok_entity_inserter
class c_havok_island_assignment_view
{
public:
	char unknown0[8];
	s_havok_active_island_array groups;
	char unknown14[0x2c - 0x14];
	c_havok_island_membership *fixed_island;
	char unknown30[0x23c - 0x30];
	bool group_per_member;

	void havok_world_assign_entity_island(s_havok_world_entity *member);
};
#undef c_havok_island_assignment_view

// The world creates the shared active island when the first movable entity arrives in shared mode.
// @retail 0x30c8e0
void c_havok_entity_inserter::havok_world_assign_entity_island(s_havok_world_entity *member)
{
	member->owner = this;
	if (member->fixed)
	{
		fixed_island->havok_island_add_entity((s_havok_indexed_island_body *)member);
		return;
	}
	if (group_per_member)
	{
		c_havok_simulation_island *group = new c_havok_simulation_island((long)this);
		group->list_index = groups.size;
		((c_havok_island_membership *)group)->havok_island_add_entity((s_havok_indexed_island_body *)member);
		groups.append(group);
		return;
	}
	if (groups.size == 0)
	{
		c_havok_simulation_island *group = new c_havok_simulation_island((long)this);
		group->list_index = groups.size;
		groups.append(group);
	}
	((c_havok_island_membership *)groups.data[0])->havok_island_add_entity((s_havok_indexed_island_body *)member);
}
