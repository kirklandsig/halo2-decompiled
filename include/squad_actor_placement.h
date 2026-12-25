/* Creates one actor of a squad at one of the squad's starting locations or at a vehicle. */

#ifndef SQUAD_ACTOR_PLACEMENT_H
#define SQUAD_ACTOR_PLACEMENT_H

/* Creates the actor of a starting location and returns it, or NONE. */
long __fastcall squad_spawn_actor_at_location(
	long vehicle_index, short location_index, short squad_index, bool collect_garbage);

#endif
