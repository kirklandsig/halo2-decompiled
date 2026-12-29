/* Once integration and cleanup finish, the world sends the step timing to its simulation listeners in
   reverse order. If a separate final listener is set, it gets the last call. */

#ifndef PHYSLIB_WORLD_POST_SIMULATION_H
#define PHYSLIB_WORLD_POST_SIMULATION_H

struct s_physlib_post_simulation_world;
struct s_physlib_step_timing;

/* Calls the simulation listeners in reverse order with the world and the step timing.
   Listeners can clear their slots during a callback. The world closes the gaps without changing
   the order of the remaining listeners, then calls its separate final listener, if present,
   with the same world and step_timing pointers.
   step_timing holds the duration of the step in seconds and its reciprocal (physlib_step_timing.h). */
void __cdecl physlib_world_notify_post_simulation(
	s_physlib_post_simulation_world *world, s_physlib_step_timing const *step_timing);

#endif
