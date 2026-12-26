/* Ground points and pathfinding sectors for actors and the objects they remember. */

#ifndef AI_PATH_LOCATIONS_H
#define AI_PATH_LOCATIONS_H

struct s_location_view;
struct s_actor_object_observation;

/* Follow parents to the root. Either output may be NULL. Write only the point in location.
   The sector goes to sector_out and is NONE if unknown.
   For roots other than bipeds and vehicles, a missing pathfinding map leaves the point untouched. */
void __fastcall path_find_root_ground_point(long object_index, long *sector_out, s_location_view *location);

/* Cache the ground contact until has_cached_location is cleared. Flyers use their vehicle or unit
   position without a sector. On foot, an airborne biped or creature in walking mode
   falls back to the actor position. */
void __fastcall actor_update_path_location(long actor_index);

/* Only a walking biped in midair must defer the update on foot. */
bool __fastcall actor_can_update_path_location(long actor_index);

/* Copy the controlling actor's path location into the observation. Without an actor, find the
   ground under the observed vehicle or the object itself. */
void __fastcall path_get_target_location(long object_index, s_actor_object_observation *target);

/* Update the cached path location of a perceived or just-lost object.
   If its outermost parent (or the object itself) is an airborne biped or creature in
   walking mode, keep the cached contact or get a location if none is cached. For other perception
   states, probe the remembered position only when uncached. */
void __stdcall prop_update_path_location(long prop_ref_index);

#endif
