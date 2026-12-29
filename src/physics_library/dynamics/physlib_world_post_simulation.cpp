// @flags /O2 /GL-
// Once integration and cleanup finish, the world sends the step timing to its simulation
// listeners in reverse order. If a separate listener is set, it gets the last call.

#include "physlib_world_body_access.h"
#include "physlib_world.h"
#include "physlib_world_post_simulation.h"
#include "layout_checks.h"

// The end of the function below reads one of these fields through the accessor of the other.
CHECK_LAYOUT(offsetof(c_physlib_world, final_post_simulation_listener) ==
	offsetof(s_physlib_saved_motion_slot, saved_dynamic_motion));

// An object that hears of the end of a step. This event calls only the second virtual method.
class c_physlib_post_simulation_listener
{
public:
	virtual void unused_first_method_slot() {}
	virtual void notify(struct s_physlib_post_simulation_world *world, s_physlib_step_timing const *step_timing) {}
};

struct s_physlib_post_simulation_listeners
{
	c_physlib_post_simulation_listener **data;
	int size;

	// Takes one entry out and moves the later ones down, so their order stays the same.
	void remove_at_ordered(int index)
	{
		size--;
		for (int i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

// The physics world. This view of c_physlib_world in physlib_world.h names only its post_simulation_listeners.
struct s_physlib_post_simulation_world
{
	char unknown0[0x84];
	s_physlib_post_simulation_listeners post_simulation_listeners;
};

// Calls each post-simulation listener, then the final listener if one is set. Listeners can clear
// their slots during a callback. The world closes the gaps before looking up the final listener,
// preserving the order of the remaining entries.
// @retail 0x318700
void __cdecl physlib_world_notify_post_simulation(
	s_physlib_post_simulation_world *world, s_physlib_step_timing const *step_timing)
{
	int i;
	for (i = world->post_simulation_listeners.size - 1; i >= 0; i--)
	{
		c_physlib_post_simulation_listener *listener = world->post_simulation_listeners.data[i];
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
	// This reads c_physlib_world::final_post_simulation_listener. A motion object keeps its saved dynamic
	// motion at the same offset, 0xc0, and the original reads both fields with this one function.
	c_physlib_post_simulation_listener *last = (c_physlib_post_simulation_listener *)
		((s_physlib_saved_motion_slot *)world)->physlib_get_saved_dynamic_motion();
	if (last)
	{
		last->notify(world, step_timing);
	}
}
