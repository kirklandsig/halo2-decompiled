/* Once integration and cleanup finish, the world sends the step timing to its simulation listeners in
   reverse order. */

#ifndef HAVOK_WORLD_POST_SIMULATION_H
#define HAVOK_WORLD_POST_SIMULATION_H

struct s_havok_post_simulation_world;
struct s_havok_post_simulation_event;

/* Calls the simulation listeners in reverse order with the world and the step timing.
   Listeners can clear their slots during a callback. The world closes the gaps in order,
   then makes the same call to its separate final listener, if present.
   step_timing points to the s_havok_step_timing of the step: its duration in seconds and the reciprocal. */
void __cdecl havok_world_notify_post_simulation(
	s_havok_post_simulation_world *world, s_havok_post_simulation_event *step_timing);

#endif
