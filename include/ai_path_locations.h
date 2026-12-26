/* Finds where objects, actors and props stand for pathfinding: the sector and the point on the ground. */

#ifndef AI_PATH_LOCATIONS_H
#define AI_PATH_LOCATIONS_H

struct s_location_view;
struct s_actor_object_observation;

/* Finds the root object's sector (NONE if unknown) and optionally its ground point. */
void __fastcall path_find_root_ground_point(long object_index, long *sector_out, s_location_view *location);

/* Caches the location until has_cached_location is cleared. */
void __fastcall actor_update_path_location(long actor_index);

/* Only a walking biped in midair must defer the update on foot. */
bool __fastcall actor_can_update_path_location(long actor_index);

/* Finds the location of an object for the observations of a prop: that of its actor if it has one, else
   the ground under its vehicle or under the object itself. */
void __fastcall path_get_target_location(long object_index, s_actor_object_observation *target);

// Refresh from the object while perceived or just lost, otherwise use the remembered position.
void __stdcall prop_update_path_location(long prop_ref_index);

#endif
