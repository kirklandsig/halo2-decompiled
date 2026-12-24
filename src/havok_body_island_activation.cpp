// @flags /O2 /GL-
// Waking the simulation island of a rigid body, asking for it to be put to sleep, and taking a constraint
// off an entity's list of listeners. Bodies of one island wake and sleep together. Havok is a third-party
// physics library.
#include "havok_referenced_objects.h"

// a simulation island
class c_havok_body_group
{
public:
	char unknown0[0x24];
	// its place in the world's list of active or of inactive islands, -1 for the island of the fixed bodies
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

class c_havok_island_deactivation_queue
{
public:
	void havok_world_cancel_body_deactivation(c_havok_referenced_object *entry);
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

// a byte-sized truth value, returned by value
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

	void activate(void);
};

#include "havok_constraint_entities.h"

// Cancels the requests to put the body to sleep and wakes its island. A body outside a world is left alone.
// @retail 0x30bc60
void hkRigidBody::activate(void)
{
	if (m_world)
	{
		((c_havok_island_deactivation_queue *)m_world)->havok_world_cancel_body_deactivation((c_havok_referenced_object *)this);
		c_havok_body_group *island = m_simulation_island;
		if (!island->active && island->index != -1)
		{
			m_world->havok_world_activate_island(island);
		}
	}
}

// Despite the name, this asks for the body's island to be put to sleep: an active island's body is queued in
// the world for deactivation.
// @retail 0x30bc90
void c_physics_body_island_view::activate(void)
{
	hkWorld *world = m_world;
	if (world)
	{
		if (island_active().value && m_simulation_island->index != -1)
		{
			world->havok_world_queue_body_deactivation(this);
		}
	}
}

// Clears the listener's slot and queues the entity in its world, which later closes the gaps in its lists.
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
