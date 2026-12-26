/* Dynamic firing points: sets of up to 32 places around an object where actors can fight from, made while
   the game runs and shared by the actors that use them. */

#ifndef DYNAMIC_FIRING_POINTS_H
#define DYNAMIC_FIRING_POINTS_H

#include "base_definitions.h"

struct s_record_motion_view;
union point3f;
struct s_path_node_position;
struct s_firing_position_definition_view;
struct s_reference;
union vector3f;
struct s_object_marker;

/* Releases the attached actor's claims and drops its set, keeping the owner. The last user frees the set. */
void __fastcall dynamic_firing_points_detach_actor(long actor_index);

/* Sets the object whose firing points the actor uses, or NONE. A change takes the actor off its old set. */
void __fastcall dynamic_firing_points_set_owner(long actor_index, long owner_index = NONE);

/* Returns an empty set of 32 cover slots, or NONE if the object's first AI property does not allow
   cover or no set is available. */
long __fastcall dynamic_firing_points_create_cover(long object_index);

/* For a cover set, offset left (pose 1), right (2) or neither (3) at the marker's height, then
   offset along its up axis in the horizontal plane. Returns true with a path point and reachable sector.
   On success reported_point, if supplied, gets the world position. */
bool __fastcall dynamic_firing_points_project_marker(
	long record_index, s_record_motion_view const *marker, short pose, point3f *reported_point,
	s_path_node_position *output, long *output_sector);

/* Returns the first set for this object and type (0 for rings, 1 for cover), or NONE. */
long __fastcall dynamic_firing_points_find(long owner, short type);

/* Counts the actor as a user unless already attached to this set. The caller releases any old set. */
void __fastcall dynamic_firing_points_attach_actor(long record_index, long actor_index);

/* Returns the firing point that a dynamic reference names, or null if its slot is not in use. The set is
   in the low 15 bits of block_or_type. */
s_firing_position_definition_view *__stdcall dynamic_firing_points_get_entry(s_reference reference);

/* The root's bounds center must be less than 15 world units from the actor. Its speed must be below
   0.1 unless ignore_speed is set. NONE fails. */
bool __fastcall dynamic_firing_points_can_attach(long actor_index, long object_index, bool ignore_speed);

/* Fills a free slot with a standing position. Poses 1 through 3 mark cover. A null direction gives
   zero yaw and pitch. Returns true for an occupied slot without replacing it, false for an index outside
   [0, 31] or a new point with no leaf or cluster. */
bool __fastcall dynamic_firing_points_add_marker(
	long record_index, s_path_node_position const *point, short entry_index, short pose, long sector_index,
	vector3f const *direction);

/* Finds up to capacity cover markers of an object and returns their number. They have three names, which
   give the types 2, 1 and 3 in this order. types may be null. */
short __stdcall dynamic_firing_points_collect_markers(
	long object_index, s_object_marker *markers, short *types, short capacity);

/* Check the current set or attach to rings around the owner. A failed check detaches the actor.
   More than five seconds of failed attachment tests, or entering a vehicle, clears the owner. */
void __stdcall dynamic_firing_points_update_actor(long actor_index);

#endif
