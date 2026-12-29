/* Tells the world's listeners about each island that a physics step processes. An island is a group of
   bodies that the solver handles together. One list hears of an island after its collision detection.
   The other hears of it after integration, the pass that advances the bodies.
   Each list runs from last to first, then drops cleared slots. */

#ifndef PHYSLIB_ISLAND_STEP_EVENTS_H
#define PHYSLIB_ISLAND_STEP_EVENTS_H

struct s_physlib_island_event_world;

/* Notifies the world's post-integration listeners in reverse order, then drops cleared slots.
   Listeners receive the island and the step timing even when the island goes to sleep instead of moving. */
void __cdecl physlib_island_notify_post_integration(s_physlib_island_event_world *world, void *island,
	void *step_timing);

/* Notifies the world's post-collision listeners in reverse order, then drops cleared slots.
   Each listener receives the island just checked for collisions and the timing of the simulation step. */
void __cdecl physlib_island_notify_post_collision(s_physlib_island_event_world *world, void *island, void *step_timing);

#endif
