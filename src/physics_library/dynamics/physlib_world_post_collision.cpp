// @flags /O2 /GL-
// The world reports the end of collision detection after it processes pending island merges
// and removes queued entities and constraints. An island is a group of bodies simulated together.
// Listeners receive the world and the timing of the current step.

#include "physlib_world_post_collision.h"

// An object that hears of the end of collision detection. This event calls only the second virtual method.
class c_physlib_post_collision_listener
{
public:
	virtual void unused_first_method_slot(void *, void *) = 0;
	virtual void on_post_collision(void *world, s_physlib_step_timing const *step_timing) = 0;
};

struct s_physlib_post_collision_listeners
{
	c_physlib_post_collision_listener **data;
	int size;
	int capacity_and_flags; // A set high bit marks borrowed storage.
};

// The physics world. This view of c_physlib_world in physlib_world.h names only its post_collision_listeners.
struct s_physlib_post_collision_world
{
	char unknown0[0x90];
	s_physlib_post_collision_listeners post_collision_listeners;
};

// Calls each post-collision listener. The last listener in the list runs first. Listeners can clear
// their slots during a callback, so the world closes the gaps only after all callbacks finish.
// @retail 0x3187a0
void __cdecl physlib_world_notify_post_collision(
	s_physlib_post_collision_world *world, s_physlib_step_timing const *step_timing)
{
	s_physlib_post_collision_listeners &listeners = world->post_collision_listeners;
	for (int i = listeners.size - 1; i >= 0; i--)
	{
		c_physlib_post_collision_listener *listener = listeners.data[i];
		if (listener)
		{
			listener->on_post_collision(world, step_timing);
		}
	}
	for (int k = listeners.size - 1; k >= 0; k--)
	{
		if (listeners.data[k] == 0)
		{
			listeners.size--;
			for (int j = k; j < listeners.size; j++)
			{
				listeners.data[j] = listeners.data[j + 1];
			}
		}
	}
}
