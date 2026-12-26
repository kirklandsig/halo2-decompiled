/* Once integration and cleanup finish, the world sends the step timing to its simulation listeners in
   reverse order. */

#ifndef HAVOK_WORLD_POST_SIMULATION_H
#define HAVOK_WORLD_POST_SIMULATION_H

struct s_havok_post_simulation_world;
struct s_havok_post_simulation_event;

/* Listeners can clear their slots during a callback. After closing the gaps in order, the world sends the
   same event to its separate final listener, if present. */
void __cdecl havok_world_notify_post_simulation(
	s_havok_post_simulation_world *world, s_havok_post_simulation_event *step_timing);

#endif
