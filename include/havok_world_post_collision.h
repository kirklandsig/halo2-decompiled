/* The world reports the end of collision detection after it processes pending island merges and removals. */

#ifndef HAVOK_WORLD_POST_COLLISION_H
#define HAVOK_WORLD_POST_COLLISION_H

struct s_havok_post_collision_world;

/* Each listener receives the world and the step duration in seconds and its reciprocal.
   The last listener runs first. Listeners can clear their slots during a callback, so the world
   closes the gaps only after all callbacks finish. */
void __cdecl havok_world_notify_post_collision(s_havok_post_collision_world *world, void *step_timing);

#endif
