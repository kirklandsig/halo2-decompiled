// @flags /O2 /GL-
// Tells the world's listeners about the islands each pass of a physics step visits. An island is a group of
// bodies that the solver handles together. One list hears of an island after its collision detection.
// The other hears of each island in the integration loop, even if it passes its sleep test. Each notification
// visits listeners in reverse order and then closes gaps left by removed listeners.

#include "physlib_island_step_events.h"

// A listener in either list. The notifications call only on_island_step. What the first function is for is unknown.
class c_physlib_island_step_observer
{
public:
	virtual void unused_slot(void *first, void *second) = 0;
	virtual void on_island_step(void *island, void *step_timing) = 0;
};

struct s_physlib_island_observer_list
{
	c_physlib_island_step_observer **data;
	int size;
	int capacity_and_flags;
};

// This view of c_physlib_world has its two lists of island step listeners.
struct s_physlib_island_event_world
{
	char unknown0[0x9c];
	s_physlib_island_observer_list post_integration_island_listeners;
	s_physlib_island_observer_list post_collision_island_listeners;
};

// Notifies the world's post-integration listeners in reverse order, then closes cleared slots.
// Listeners receive the island and the step timing even when the island goes to sleep instead of moving.
// @retail 0x318830
void __cdecl physlib_island_notify_post_integration(s_physlib_island_event_world *world, void *island,
	void *step_timing)
{
	s_physlib_island_observer_list &listeners = world->post_integration_island_listeners;
	for (int listener_index = listeners.size - 1; listener_index >= 0; listener_index--)
	{
		c_physlib_island_step_observer *listener = listeners.data[listener_index];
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
void __cdecl physlib_island_notify_post_collision(s_physlib_island_event_world *world, void *island, void *step_timing)
{
	s_physlib_island_observer_list &listeners = world->post_collision_island_listeners;
	for (int listener_index = listeners.size - 1; listener_index >= 0; listener_index--)
	{
		c_physlib_island_step_observer *listener = listeners.data[listener_index];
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
