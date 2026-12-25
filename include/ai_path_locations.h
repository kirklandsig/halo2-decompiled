/* Finds where objects, actors and props stand for pathfinding: the sector and the point on the ground. */

#ifndef AI_PATH_LOCATIONS_H
#define AI_PATH_LOCATIONS_H

struct s_location_view;
struct s_location_target_view;

/* Finds the root object's sector (NONE if unknown) and optionally its ground point. */
void __fastcall path_find_root_ground_point(long object_index, long *location_index, s_location_view *location);

/* Caches the location until location_valid is cleared. */
void __fastcall actor_update_path_location(long actor_index);

/* Only an actor on foot with an airborne biped in physics mode 1 must defer the update. */
bool __fastcall actor_can_update_path_location(long actor_index);

/* Finds the location of an object for the observations of a prop: that of its actor if it has one, else
   the ground under its vehicle or under the object itself. */
void __fastcall path_get_target_location(long object_index, s_location_target_view *target);

/* For reference states 1 and 2, refresh from the object unless an airborne biped or creature in physics
   mode 1 prevents a ground update and a cached location exists. */
void __stdcall prop_update_path_location(long prop_ref_index);

#endif
