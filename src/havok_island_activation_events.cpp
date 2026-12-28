// @flags /O2 /GL-
// When an island wakes or sleeps, world listeners receive the island first. Each entity's listeners
// then receive that entity. Each list runs in reverse order. Removing a listener only clears its slot,
// so a callback can leave during the notification. A second backward pass removes
// empty slots without changing the order of the remaining listeners.

#include "havok_island_activation_events.h"

// The two kinds of listener order their virtual functions differently. Slot 0 is the destructor in both.
// World island listeners place activation in slot 1 and deactivation in slot 2.
// Entity listeners reverse that order: deactivation in slot 1 and activation in slot 2.
class c_havok_island_activation_listener
{
public:
	virtual void slot_0() = 0;
	virtual void on_island_activated_or_entity_deactivated(void *subject) = 0;
	virtual void on_island_deactivated_or_entity_activated(void *subject) = 0;
};

struct s_havok_activation_listener_array
{
	c_havok_island_activation_listener **data;
	long size;
	unsigned long capacity_and_flags;

	void remove_at_and_copy(long index)
	{
		size--;
		for (long i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

struct s_havok_activation_event_entity
{
	char unknown0[0x70];
	s_havok_activation_listener_array listeners;
};

struct s_havok_activation_event_island
{
	char unknown0[0x3c];
	s_havok_activation_event_entity **entities;
	long count;
};

struct s_havok_activation_event_world
{
	char unknown0[0x78];
	s_havok_activation_listener_array listeners;
};

// Notifies world listeners and then each entity's listeners that the island is awake.
// Activation uses slot 1 for the world and slot 2 for entities.
// @retail 0x318540
void __cdecl havok_island_notify_activation(s_havok_activation_event_world *world, s_havok_activation_event_island *group)
{
	for (long i = world->listeners.size - 1; i >= 0; i--)
	{
		c_havok_island_activation_listener *listener = world->listeners.data[i];
		if (listener)
		{
			listener->on_island_activated_or_entity_deactivated(group);
		}
	}
	for (long j = world->listeners.size - 1; j >= 0; j--)
	{
		if (world->listeners.data[j] == 0)
		{
			world->listeners.remove_at_and_copy(j);
		}
	}
	for (long k = 0; k < group->count; k++)
	{
		s_havok_activation_listener_array &listeners = group->entities[k]->listeners;
		for (long i = listeners.size - 1; i >= 0; i--)
		{
			c_havok_island_activation_listener *listener = listeners.data[i];
			if (listener)
			{
				listener->on_island_deactivated_or_entity_activated(group->entities[k]);
			}
		}
		for (long j = listeners.size - 1; j >= 0; j--)
		{
			if (listeners.data[j] == 0)
			{
				listeners.remove_at_and_copy(j);
			}
		}
	}
}

// Notifies world listeners and then each entity's listeners that the island is asleep.
// Deactivation uses slot 2 for the world and slot 1 for entities.
// @retail 0x318620
void __cdecl havok_island_notify_deactivation(s_havok_activation_event_world *world, s_havok_activation_event_island *group)
{
	for (long i = world->listeners.size - 1; i >= 0; i--)
	{
		c_havok_island_activation_listener *listener = world->listeners.data[i];
		if (listener)
		{
			listener->on_island_deactivated_or_entity_activated(group);
		}
	}
	for (long j = world->listeners.size - 1; j >= 0; j--)
	{
		if (world->listeners.data[j] == 0)
		{
			world->listeners.remove_at_and_copy(j);
		}
	}
	for (long k = 0; k < group->count; k++)
	{
		s_havok_activation_listener_array &listeners = group->entities[k]->listeners;
		for (long i = listeners.size - 1; i >= 0; i--)
		{
			c_havok_island_activation_listener *listener = listeners.data[i];
			if (listener)
			{
				listener->on_island_activated_or_entity_deactivated(group->entities[k]);
			}
		}
		for (long j = listeners.size - 1; j >= 0; j--)
		{
			if (listeners.data[j] == 0)
			{
				listeners.remove_at_and_copy(j);
			}
		}
	}
}
