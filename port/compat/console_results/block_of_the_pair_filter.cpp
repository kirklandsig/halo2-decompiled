// Build a physics world to check the allocation of its pair filter. The constructor must preserve the filter's
// block size.

#include "../../../src/havok_world_construction.cpp"
#include "check.h"
#include "memory_blocks.h"

/* Stand in for the other services the world constructor needs to reach the pair filter allocation. */
static long port_broadphase_storage[0x40];

c_havok_pair_dispatch_table::c_havok_pair_dispatch_table() {}
c_havok_contact_constraint_factory::c_havok_contact_constraint_factory(void *) {}
s_havok_collision_dispatcher::s_havok_collision_dispatcher(void *entry, c_havok_referenced_object *empty)
	: c_havok_dispatcher_base(entry)
{
	empty->reference_count++;
}

c_havok_simulation_island::c_havok_simulation_island(long)
	: dirty(false), is_awake(false), successful_check_count(0), can_add_pairs_directly(false)
{
}

s_havok_world_object_description::s_havok_world_object_description() {}
s_havok_entity_description::s_havok_entity_description() {}
s_havok_body_description::s_havok_body_description() { pairs.capacity_and_flags = 0x80000000; }
c_havok_rigid_body::c_havok_rigid_body(s_havok_body_description const *) {}
void c_havok_pair_factory_setup::havok_world_register_contact_factories() {}
hkEntity *hkWorld::entity_world_insert(hkEntity *entity) { return entity; }
c_havok_world_broadphase *__cdecl havok_axis_sweep_create(long, long, int)
{
	return (c_havok_world_broadphase *)port_broadphase_storage;
}

static void port_test(void)
{
	static __m128 room[0x400 / sizeof(__m128)];
	static __m128 description[sizeof(s_havok_world_settings) / sizeof(__m128) + 1];

	port_make_memory();
	c_havok_world *world = ::new (room) c_havok_world(*(s_havok_world_settings *)description, k_havok_world_version);

	port_check_block(world->pair_filter, 8, 4, "the world's pair filter");
}
