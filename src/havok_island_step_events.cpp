// @flags /O2 /GL-
// The world notifies separate listener lists after integration and collision detection. Each pass
// visits listeners in reverse order and then closes gaps left by removed listeners.

#include "havok_island_step_events.h"

class c_havok_island_step_observer
{
public:
	virtual void slot0(void *first, void *second) = 0;
	virtual void on_island_step(void *island, void *step_timing) = 0;
};

struct s_havok_island_observer_list
{
	c_havok_island_step_observer **data;
	int size;
	int capacity;
};

struct s_havok_island_event_world
{
	char unknown0[0x9c];
	s_havok_island_observer_list post_integration_listeners;
	s_havok_island_observer_list post_collision_listeners;
};

// Notifies the world's post-integration listeners in reverse order, then closes cleared slots.
// Listeners receive the island and the step timing even when the island goes to sleep instead of moving.
// @retail 0x318830
void __cdecl havok_island_notify_post_integration(s_havok_island_event_world *world, void *island, void *step_timing)
{
	s_havok_island_observer_list &listeners = world->post_integration_listeners;
	for (int listener_index = listeners.size - 1; listener_index >= 0; listener_index--)
	{
		c_havok_island_step_observer *listener = listeners.data[listener_index];
		if (listener)
		{
			listener->on_island_step(island, step_timing);
		}
	}
	for (int slot_index = listeners.size - 1; slot_index >= 0; slot_index--)
	{
		if (listeners.data[slot_index] == 0)
		{
			listeners.size--;
			for (int shift_index = slot_index; shift_index < listeners.size; shift_index++)
			{
				listeners.data[shift_index] = listeners.data[shift_index + 1];
			}
		}
	}
}

// Notifies the world's post-collision listeners in reverse order, then closes cleared slots.
// Each listener receives the island just checked for collisions and the timing of the simulation step.
// @retail 0x3188c0
void __cdecl havok_island_notify_post_collision(s_havok_island_event_world *world, void *island, void *step_timing)
{
	s_havok_island_observer_list &listeners = world->post_collision_listeners;
	for (int listener_index = listeners.size - 1; listener_index >= 0; listener_index--)
	{
		c_havok_island_step_observer *listener = listeners.data[listener_index];
		if (listener)
		{
			listener->on_island_step(island, step_timing);
		}
	}
	for (int slot_index = listeners.size - 1; slot_index >= 0; slot_index--)
	{
		if (listeners.data[slot_index] == 0)
		{
			listeners.size--;
			for (int shift_index = slot_index; shift_index < listeners.size; shift_index++)
			{
				listeners.data[shift_index] = listeners.data[shift_index + 1];
			}
		}
	}
}
