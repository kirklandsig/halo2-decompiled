/* A squad member starts at a scenario location or at the spawn marker on a vehicle. */

#ifndef SQUAD_ACTOR_PLACEMENT_H
#define SQUAD_ACTOR_PLACEMENT_H

/* Create a squad member at a starting location and return its actor index.
   Start with the location's character or the squad default. The squad can substitute another
   character. vehicle_index is a vehicle to start from, or NONE. If it has a spawn marker, use the marker's
   world position and facing and keep the location name. This also clears the location's path node binding,
   which ties a position to a moving object (path_node_bindings.h).
   Optionally collect garbage before creation. Return NONE for location_index NONE,
   a missing character or failed creation. */
long __fastcall squad_spawn_actor_at_location(
	long vehicle_index, short location_index, short squad_index, bool collect_garbage);

#endif
