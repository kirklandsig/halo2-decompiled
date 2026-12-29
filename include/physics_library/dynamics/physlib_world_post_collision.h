/* The world reports the end of collision detection after it processes pending island merges
   and removes queued entities and constraints. An island is a group of bodies simulated together. */

#ifndef PHYSLIB_WORLD_POST_COLLISION_H
#define PHYSLIB_WORLD_POST_COLLISION_H

struct s_physlib_post_collision_world;
struct s_physlib_step_timing;

/* Calls each post-collision listener with the world and step_timing, which holds the step duration in
   seconds and its reciprocal. The last listener runs first. Listeners can clear their slots during a
   callback, so the world closes the gaps only after all callbacks finish. */
void __cdecl physlib_world_notify_post_collision(
	s_physlib_post_collision_world *world, s_physlib_step_timing const *step_timing);

#endif
