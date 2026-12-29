/* When an island wakes or sleeps, world listeners receive the island before each body's listeners receive that body.
   Each list runs from last to first, then drops cleared slots. */

#ifndef HAVOK_ISLAND_ACTIVATION_EVENTS_H
#define HAVOK_ISLAND_ACTIVATION_EVENTS_H

struct s_havok_activation_event_world;
struct s_havok_activation_event_island;

/* Notify the world and all bodies that the island is awake. */
void __cdecl havok_island_notify_activation(
	s_havok_activation_event_world *world, s_havok_activation_event_island *island);

/* Notify the world and all bodies that the island has gone to sleep. */
void __cdecl havok_island_notify_deactivation(
	s_havok_activation_event_world *world, s_havok_activation_event_island *island);

#endif
