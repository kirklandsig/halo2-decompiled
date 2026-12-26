/* A squad member starts at a scenario location or at the spawn marker on a vehicle. */

#ifndef SQUAD_ACTOR_PLACEMENT_H
#define SQUAD_ACTOR_PLACEMENT_H

/* Use the location's character or the squad default. A vehicle marker overrides position and
   facing only. Optionally collect garbage before creation. Return the actor index, or NONE for
   location_index NONE, a missing character or failed creation. */
long __fastcall squad_spawn_actor_at_location(
	long vehicle_index, short location_index, short squad_index, bool collect_garbage);

#endif
