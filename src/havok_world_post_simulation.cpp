// @flags /O2 /GL-
// Once integration and cleanup finish, the world sends the step timing to its simulation
// listeners in reverse order. If a separate listener is set, it gets the last call.

#include "havok_world_body_access.h"
#include "havok_world.h"
#include "havok_world_post_simulation.h"
#include "layout_checks.h"

CHECK_LAYOUT(offsetof(c_havok_world, final_post_simulation_listener) ==
	offsetof(s_havok_saved_motion_slot, saved_dynamic_motion));

class c_havok_post_simulation_listener
{
public:
	virtual void unused_first_method_slot() {}
	virtual void notify(struct s_havok_post_simulation_world *source, s_havok_post_simulation_event *event) {}
};

struct s_havok_post_simulation_listeners
{
	c_havok_post_simulation_listener **data;
	int size;

	void remove_at_ordered(int index)
	{
		size--;
		for (int i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

struct s_havok_post_simulation_world
{
	char unknown0[0x84];
	s_havok_post_simulation_listeners post_simulation_listeners;
};

// Calls each post-simulation listener, then the final listener if one is set. Listeners can clear
// their slots during a callback. The world closes the gaps before looking up the final listener,
// preserving the order of the remaining entries.
// @retail 0x318700
void __cdecl havok_world_notify_post_simulation(s_havok_post_simulation_world *world, s_havok_post_simulation_event *step_timing)
{
	int i;
	for (i = world->post_simulation_listeners.size - 1; i >= 0; i--)
	{
		c_havok_post_simulation_listener *listener = world->post_simulation_listeners.data[i];
		if (listener)
		{
			listener->notify(world, step_timing);
		}
	}
	for (i = world->post_simulation_listeners.size - 1; i >= 0; i--)
	{
		if (world->post_simulation_listeners.data[i] == 0)
		{
			world->post_simulation_listeners.remove_at_ordered(i);
		}
	}
	// This reads c_havok_world::final_post_simulation_listener. A motion object keeps its saved dynamic
	// motion at the same offset, 0xc0, and the original reads both fields with this one function.
	c_havok_post_simulation_listener *last = (c_havok_post_simulation_listener *)
		((s_havok_saved_motion_slot *)world)->havok_get_saved_dynamic_motion();
	if (last)
	{
		last->notify(world, step_timing);
	}
}
