// The game adds an entity, such as a rigid body, to the simulation world.
// It first makes room if the world is full and can request that the entity start asleep.

#include "base_definitions.h"
#include "physlib_components.h"
// @flags /O2 /arch:SSE /Gr

enum
{
	k_physlib_world_entity_limit = 850
};

extern long g_physlib_world_entity_count;
extern c_physlib_game_world *g_physics_simulation_world;

// The declarations stay in this order to match the original's code.
void physlib_recover_pending_islands();
void physlib_enforce_entity_limit(long component_index);

// Adds an entity to the simulation world. If the world has 850 entities or more, it first tries to evict objects to
// make room. Eviction spares the incoming object's physics component. If no candidate qualifies, the console's code
// retries indefinitely. The PC version gives up and adds the entity anyway.
// A sleep request is queued only for a body alone in an active, non-fixed simulation island, the group of bodies
// solved together. Finally, the game checks islands marked for recovery after a change in overflow memory use.
// Recovery can give selected client copies fixed motion or request deletion of other objects.
// Client copies are a client's copies of objects that the host controls.
// @retail 0x1c39c0
void __stdcall physlib_world_add_entity(void *entity, bool starts_asleep)
{
	// Read through the parameter's address to keep it on the stack and match the original's code.
	void *const *entity_address = &entity;
	if (g_physlib_world_entity_count >= k_physlib_world_entity_limit)
	{
		physlib_enforce_entity_limit(physlib_entity_property_get((c_physlib_entity_view *)*entity_address, PHYSLIB_PROPERTY_COMPONENT_INDEX));
	}
	++g_physlib_world_entity_count;
	g_physics_simulation_world->entity_world_insert((c_physlib_entity_view *)*entity_address);
	if ((byte)starts_asleep && ((c_physics_body_island_view *)*entity_address)->m_simulation_island->m_entity_count == 1)
	{
		((c_physics_body_island_view *)*entity_address)->queue_deactivation();
	}
	physlib_recover_pending_islands();
}
