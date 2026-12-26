/* The world notifies separate listener lists after integration and collision detection.
   Each list runs from last to first, then drops cleared slots. */

#ifndef HAVOK_ISLAND_STEP_EVENTS_H
#define HAVOK_ISLAND_STEP_EVENTS_H

struct s_havok_island_event_world;

/* Listeners receive the island and the step timing even when the island goes to sleep instead of moving. */
void __cdecl havok_island_notify_post_integration(s_havok_island_event_world *world, void *island, void *step_timing);

/* Each listener receives the island just checked for collisions and the timing of the simulation step. */
void __cdecl havok_island_notify_post_collision(s_havok_island_event_world *world, void *island, void *step_timing);

#endif
