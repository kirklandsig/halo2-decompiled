// Checks that a new physics world's pair filter keeps the block size written by the allocator.

#include "../../../src/physics_library/dynamics/physlib_world_construction.cpp"
#include "check.h"
#include "memory_blocks.h"

/* Stand in for the other services the world constructor needs to reach the pair filter allocation.
   The dispatcher takes a reference to the contact factory, because the world constructor then gives up its own. */
alignas(c_physlib_world_broadphase) static byte port_broadphase_storage[sizeof(c_physlib_world_broadphase)];

c_physlib_pair_dispatch_table::c_physlib_pair_dispatch_table() {}
c_physlib_contact_constraint_factory::c_physlib_contact_constraint_factory(void *) {}
s_physlib_collision_dispatcher::s_physlib_collision_dispatcher(void *default_agent_factory,
	c_physlib_referenced_object *contact_factory)
	: c_physlib_dispatcher_base(default_agent_factory)
{
	contact_factory->reference_count++;
}

c_physlib_simulation_island::c_physlib_simulation_island(long)
	: dirty(false), is_awake(false), successful_strict_check_count(0), can_add_pairs_directly(false)
{
}

s_physlib_world_object_description::s_physlib_world_object_description() {}
s_physlib_entity_description::s_physlib_entity_description() {}
s_physlib_body_description::s_physlib_body_description() { properties.capacity_and_flags = k_physlib_array_unowned_flag; }
c_physlib_rigid_body::c_physlib_rigid_body(s_physlib_body_description const *) {}
void c_physlib_pair_factory_setup::physlib_world_register_contact_factories() {}
c_physlib_entity_view *c_physlib_game_world::entity_world_insert(c_physlib_entity_view *entity) { return entity; }
c_physlib_world_broadphase *__cdecl physlib_axis_sweep_create(long, long, int)
{
	return (c_physlib_world_broadphase *)port_broadphase_storage;
}

static void port_test(void)
{
	long const expected_filter_bytes = 8, expected_pair_filter_tag = 4;
	alignas(c_physlib_world) static byte room[sizeof(c_physlib_world)];
	static s_physlib_world_settings description;

	port_make_memory();
	description.solver_iteration_count = 1; /* The world takes the reciprocal of this count. */
	c_physlib_world *world = ::new (room) c_physlib_world(description, k_physlib_world_version);

	port_check_block(world->pair_filter, expected_filter_bytes, expected_pair_filter_tag, "the world's pair filter");
}
