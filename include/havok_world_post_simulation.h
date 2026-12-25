/* Once integration and cleanup finish, the world sends the step timing to its simulation listeners in
   reverse order. */

#ifndef HAVOK_WORLD_POST_SIMULATION_H
#define HAVOK_WORLD_POST_SIMULATION_H

struct s_havok_saved_motion_slot;
struct s_havok_post_simulation_event;

/* Listeners can clear their slots during a callback. The world closes the gaps before looking up the final
   listener, preserving the order of the remaining entries. */
void __cdecl havok_world_notify_post_simulation(
	s_havok_saved_motion_slot *source, s_havok_post_simulation_event *event);

#endif
