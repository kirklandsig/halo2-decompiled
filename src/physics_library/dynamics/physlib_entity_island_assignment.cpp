// @flags /O2 /GL- /GX
// The physics world assigns each new entity to a simulation island, a group of bodies that it solves together.
// Fixed entities share the fixed island. Other entities either get their own island or share the first active island.
#include "physlib_growable_array.h"
#include "physlib_simulation_island.h"

PHYSLIB_GROWABLE_ARRAY(s_physlib_active_island_array, c_physlib_simulation_island *);

class c_physlib_entity_inserter;

// The entity as the assignment sees it: with its world.
#define s_physlib_assigned_entity_view s_physlib_world_entity
struct s_physlib_assigned_entity_view
{
	char unknown0[8];
	c_physlib_entity_inserter *owner;
	char unknown0c[0x40 - 0xc];
	bool fixed;
};
#undef s_physlib_assigned_entity_view

// This view of c_physlib_entity_inserter in physlib_entity_reinsertion.h has the active islands and the fixed one.
#define c_physlib_island_assignment_view c_physlib_entity_inserter
class c_physlib_island_assignment_view
{
public:
	char unknown0[8];
	s_physlib_active_island_array active_islands;
	char unknown14[0x2c - 0x14];
	c_physlib_island_membership *fixed_island;
	char unknown30[0x23c - 0x30];
	bool uses_separate_islands;

	void physlib_world_assign_entity_island(s_physlib_world_entity *entity);
};
#undef c_physlib_island_assignment_view

// Tells the entity which world it is in and adds it to an island. A fixed entity joins the fixed island.
// A movable one gets a new island of its own if the world uses separate islands. Otherwise it joins the first
// active island, which the world creates when the first movable entity arrives.
// @retail 0x30c8e0
void c_physlib_entity_inserter::physlib_world_assign_entity_island(s_physlib_world_entity *entity)
{
	entity->owner = this;
	if (entity->fixed)
	{
		fixed_island->physlib_island_add_entity((s_physlib_indexed_island_body *)entity);
		return;
	}
	if (uses_separate_islands)
	{
		c_physlib_simulation_island *island = new c_physlib_simulation_island((long)this);
		island->list_index = active_islands.size;
		((c_physlib_island_membership *)island)->physlib_island_add_entity((s_physlib_indexed_island_body *)entity);
		active_islands.append(island);
		return;
	}
	if (active_islands.size == 0)
	{
		c_physlib_simulation_island *island = new c_physlib_simulation_island((long)this);
		island->list_index = active_islands.size;
		active_islands.append(island);
	}
	((c_physlib_island_membership *)active_islands.data[0])->physlib_island_add_entity((s_physlib_indexed_island_body *)entity);
}
