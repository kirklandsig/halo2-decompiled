// @flags /O2 /GL-
// An island is a group of bodies that wake and sleep together. When it wakes or sleeps, world listeners
// receive the island first. Each body's listeners then receive that body. Each list runs in reverse order.
// A listener can remove itself during notification because removal only clears its slot.
// A second backward pass removes empty slots without changing the order of the remaining listeners.

#include "physlib_island_activation_events.h"

// The two kinds of listener order their virtual functions differently. Slot 0 is the destructor in both.
// World island listeners place activation in slot 1 and deactivation in slot 2.
// Entity listeners reverse that order: deactivation in slot 1 and activation in slot 2.
class c_physlib_island_activation_listener
{
public:
	virtual void destructor_slot() = 0;
	virtual void on_island_activated_or_entity_deactivated(void *subject) = 0;
	virtual void on_island_deactivated_or_entity_activated(void *subject) = 0;
};

// A list of listeners. Removing one during a notification clears its slot to null.
struct s_physlib_activation_listener_array
{
	c_physlib_island_activation_listener **data;
	long size;
	unsigned long capacity_and_flags;

	// Takes out one slot and moves the later ones down, so the order stays.
	void remove_at_and_copy(long index)
	{
		size--;
		for (long i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

// The entity, the island and the world as the notifications see them: with their listeners or their entities.
struct s_physlib_activation_event_entity
{
	char unknown0[0x70];
	s_physlib_activation_listener_array listeners;
};

struct s_physlib_activation_event_island
{
	char unknown0[0x3c];
	s_physlib_activation_event_entity **entities;
	long count;
};

struct s_physlib_activation_event_world
{
	char unknown0[0x78];
	s_physlib_activation_listener_array listeners;
};

// Notifies world listeners and then each entity's listeners that the island is awake.
// Activation uses slot 1 for the world and slot 2 for entities.
// @retail 0x318540
void __cdecl physlib_island_notify_activation(s_physlib_activation_event_world *world, s_physlib_activation_event_island *island)
{
	for (long i = world->listeners.size - 1; i >= 0; i--)
	{
		c_physlib_island_activation_listener *listener = world->listeners.data[i];
		if (listener)
		{
			listener->on_island_activated_or_entity_deactivated(island);
		}
	}
	for (long j = world->listeners.size - 1; j >= 0; j--)
	{
		if (world->listeners.data[j] == 0)
		{
			world->listeners.remove_at_and_copy(j);
		}
	}
	for (long k = 0; k < island->count; k++)
	{
		s_physlib_activation_listener_array &listeners = island->entities[k]->listeners;
		for (long i = listeners.size - 1; i >= 0; i--)
		{
			c_physlib_island_activation_listener *listener = listeners.data[i];
			if (listener)
			{
				listener->on_island_deactivated_or_entity_activated(island->entities[k]);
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
void __cdecl physlib_island_notify_deactivation(s_physlib_activation_event_world *world, s_physlib_activation_event_island *island)
{
	for (long i = world->listeners.size - 1; i >= 0; i--)
	{
		c_physlib_island_activation_listener *listener = world->listeners.data[i];
		if (listener)
		{
			listener->on_island_deactivated_or_entity_activated(island);
		}
	}
	for (long j = world->listeners.size - 1; j >= 0; j--)
	{
		if (world->listeners.data[j] == 0)
		{
			world->listeners.remove_at_and_copy(j);
		}
	}
	for (long k = 0; k < island->count; k++)
	{
		s_physlib_activation_listener_array &listeners = island->entities[k]->listeners;
		for (long i = listeners.size - 1; i >= 0; i--)
		{
			c_physlib_island_activation_listener *listener = listeners.data[i];
			if (listener)
			{
				listener->on_island_activated_or_entity_deactivated(island->entities[k]);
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
