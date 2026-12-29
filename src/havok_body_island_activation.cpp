// @flags /O2 /GL-
// Waking the simulation island of a rigid body, asking for it to be put to sleep, and taking a constraint
// off an entity's list of listeners. Bodies of one island wake and sleep together. Havok is a third-party
// physics library.
#include "havok_components.h"
#include "havok_constraint_entities.h"
#include "havok_world_island_transitions.h"

enum
{
	k_havok_fixed_island_index = -1
};

// Cancels the body's pending sleep requests and wakes its island if it is asleep and not fixed.
// A body outside a world does nothing. A fixed body still cancels its pending sleep requests.
// A duplicate request can survive if cancellation moves it into a slot already checked.
// @retail 0x30bc60
void hkRigidBody::activate(void)
{
	if (m_world)
	{
		((c_havok_island_deactivation_queue *)m_world)->havok_world_cancel_body_deactivation((c_havok_referenced_object *)this);
		c_havok_body_group *island = m_simulation_island;
		if (!island->active && island->index != k_havok_fixed_island_index)
		{
			m_world->havok_world_activate_island(island);
		}
	}
}

// Queues an active non-fixed body for sleep. The world retains the body so the request follows
// it if it changes islands before the queue is processed.
// @retail 0x30bc90
void c_physics_body_island_view::queue_deactivation(void)
{
	hkWorld *world = m_world;
	if (world)
	{
		if (island_active().value && m_simulation_island->index != k_havok_fixed_island_index)
		{
			world->havok_world_queue_body_deactivation(this);
		}
	}
}

// Removes the constraint as a listener by clearing its slot in the entity's constraint list.
// If the entity belongs to a world, it queues the entity for list compaction.
// The constraint must be registered. Otherwise the original writes zero to the word before the list.
// @retail 0x30bcc0
void c_havok_constraint_entity_view::havok_entity_remove_constraint_listener(void *constraint)
{
	constraints[index_of(constraint)] = 0;
	if (m_world)
	{
		m_world->havok_world_queue_entity_compaction(this);
	}
}
