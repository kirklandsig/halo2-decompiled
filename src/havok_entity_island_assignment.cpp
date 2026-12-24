// @flags /O2 /GL- /GX
// Havok (third-party physics library): adding a member to one of an owner's
// groups: a fixed member to the owner's own group, any other to a new group
// when the owner makes one per member, else to the first group, made when
// there is none.
#include "havok_growable_array.h"
#include "havok_simulation_island.h"

struct s_havok_indexed_island_body;

class c_havok_island_membership
{
public:
	void havok_island_add_entity(s_havok_indexed_island_body *member);
};

ELEMENTS_2D91D0(s_havok_active_island_array, c_havok_simulation_island *);

class c_havok_entity_inserter;

struct s_havok_world_entity
{
	char unknown0[8];
	c_havok_entity_inserter *owner;
	char unknown0c[0x40 - 0xc];
	bool fixed;
};

class c_havok_entity_inserter
{
public:
	char unknown0[8];
	s_havok_active_island_array groups;
	char unknown14[0x2c - 0x14];
	c_havok_island_membership *fixed_group;
	char unknown30[0x23c - 0x30];
	bool group_per_member;

	void havok_world_assign_entity_island(s_havok_world_entity *member);
};

// Sets the world pointer and adds the entity to the fixed island, a new island or the shared active island.
// @retail 0x30c8e0
void c_havok_entity_inserter::havok_world_assign_entity_island(s_havok_world_entity *member)
{
	member->owner = this;
	if (member->fixed)
	{
		fixed_group->havok_island_add_entity((s_havok_indexed_island_body *)member);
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
