// Checks that a new physics world's pair filter keeps the block size written by the allocator.

#include "../../../src/havok_world_construction.cpp"
#include "check.h"
#include "memory_blocks.h"

/* Stand in for the other services the world constructor needs to reach the pair filter allocation.
   The dispatcher takes a reference to the contact factory, because the world constructor then gives up its own. */
alignas(c_havok_world_broadphase) static byte port_broadphase_storage[sizeof(c_havok_world_broadphase)];

c_havok_pair_dispatch_table::c_havok_pair_dispatch_table() {}
c_havok_contact_constraint_factory::c_havok_contact_constraint_factory(void *) {}
s_havok_collision_dispatcher::s_havok_collision_dispatcher(void *entry, c_havok_referenced_object *empty)
	: c_havok_dispatcher_base(entry)
{
	empty->reference_count++;
}

c_havok_simulation_island::c_havok_simulation_island(long)
	: dirty(false), is_awake(false), successful_strict_check_count(0), can_add_pairs_directly(false)
{
}

s_havok_world_object_description::s_havok_world_object_description() {}
s_havok_entity_description::s_havok_entity_description() {}
s_havok_body_description::s_havok_body_description() { properties.capacity_and_flags = k_havok_array_unowned_flag; }
c_havok_rigid_body::c_havok_rigid_body(s_havok_body_description const *) {}
void c_havok_pair_factory_setup::havok_world_register_contact_factories() {}
hkEntity *hkWorld::entity_world_insert(hkEntity *entity) { return entity; }
c_havok_world_broadphase *__cdecl havok_axis_sweep_create(long, long, int)
{
	return (c_havok_world_broadphase *)port_broadphase_storage;
}

static void port_test(void)
{
	long const expected_filter_bytes = 8, expected_pair_filter_tag = 4;
	alignas(c_havok_world) static byte room[sizeof(c_havok_world)];
	static s_havok_world_settings description;

	port_make_memory();
	description.solver_iteration_count = 1; /* The world takes the reciprocal of this count. */
	c_havok_world *world = ::new (room) c_havok_world(description, k_havok_world_version);

	port_check_block(world->pair_filter, expected_filter_bytes, expected_pair_filter_tag, "the world's pair filter");
}
