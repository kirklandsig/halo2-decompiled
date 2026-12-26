// @flags /O2 /GL-
// Waking the simulation island of a rigid body, asking for it to be put to sleep, and taking a constraint
// off an entity's list of listeners. Bodies of one island wake and sleep together. Havok is a third-party
// physics library.
#include "havok_referenced_objects.h"
#include "havok_world_island_transitions.h"

enum
{
	k_havok_fixed_island_index = -1
};

class c_havok_body_group
{
public:
	char unknown0[0x24];
	// This indexes the active or inactive island list. The fixed island has index -1.
	long index;
	char unknown28;
	bool active;
};

class hkWorld
{
public:
	void havok_world_queue_body_deactivation(void *pending);
	void havok_world_activate_island(c_havok_body_group *island);
	void havok_world_queue_entity_compaction(void *pending);
};

class hkRigidBody
{
public:
	char unknown0[8];
	hkWorld *m_world;
	char unknown0c[0x44 - 0xc];
	c_havok_body_group *m_simulation_island;

	void activate(void);
};

// The island returns its activity flag as a single byte.
struct s_havok_island_active_flag
{
	bool value;
};

class c_physics_body_island_view
{
public:
	char unknown0[8];
	hkWorld *m_world;
	char unknown0c[0x44 - 0xc];
	c_havok_body_group *m_simulation_island;

	s_havok_island_active_flag island_active() const
	{
		s_havok_island_active_flag result;
		result.value = m_simulation_island->active;
		return result;
	}

	void queue_deactivation(void);
};

#include "havok_constraint_entities.h"

// For a body in a world, cancels pending sleep requests and wakes the island unless it is the fixed island.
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

// Clears the listener's slot. If the entity belongs to a world, it queues the entity for list compaction.
// For a listener that is not in the list the original writes the zero into the word before the list.
// @retail 0x30bcc0
void c_havok_constraint_entity_view::havok_entity_remove_constraint_listener(void *listener)
{
	listeners[index_of(listener)] = 0;
	if (m_world)
	{
		m_world->havok_world_queue_entity_compaction(this);
	}
}
