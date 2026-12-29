/* When an island wakes or sleeps, world listeners receive the island before each body's listeners receive that body.
   Each list runs from last to first, then drops cleared slots. */

#ifndef PHYSLIB_ISLAND_ACTIVATION_EVENTS_H
#define PHYSLIB_ISLAND_ACTIVATION_EVENTS_H

struct s_physlib_activation_event_world;
struct s_physlib_activation_event_island;

/* Notify the world and all bodies that the island is awake. */
void __cdecl physlib_island_notify_activation(
	s_physlib_activation_event_world *world, s_physlib_activation_event_island *island);

/* Notify the world and all bodies that the island has gone to sleep. */
void __cdecl physlib_island_notify_deactivation(
	s_physlib_activation_event_world *world, s_physlib_activation_event_island *island);

#endif
