/* When an island wakes or sleeps, world listeners receive the island first. */

#ifndef HAVOK_ISLAND_ACTIVATION_EVENTS_H
#define HAVOK_ISLAND_ACTIVATION_EVENTS_H

struct s_havok_activation_event_world;
struct s_havok_activation_event_island;

/* Activation uses slot 1 for the world and slot 2 for entities. */
void __cdecl havok_island_notify_activation(
	s_havok_activation_event_world *world, s_havok_activation_event_island *group);

/* Deactivation uses slot 2 for the world and slot 1 for entities. */
void __cdecl havok_island_notify_deactivation(
	s_havok_activation_event_world *world, s_havok_activation_event_island *group);

#endif
