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

/* Releases the actor's current firing position and clears its dynamic references. The last user frees the
   set. */
void __fastcall dynamic_firing_points_detach_actor(long actor_index);

/* Sets the object whose firing points the actor uses, or NONE. A change takes the actor off its old set. */
void __fastcall dynamic_firing_points_set_owner(long actor_index, long owner_index = NONE);

/* Makes a set of 32 unused slots for the cover markers of an object, if its definition allows cover (bit 2
   in the flags of its first AI property). Returns NONE if not. */
long __fastcall dynamic_firing_points_create_cover(long object_index);

/* Finds a reachable cover point at the marker's height. */
bool __fastcall dynamic_firing_points_project_marker(
	long record_index, s_record_motion_view const *motion, short mode, point3f *reported_point,
	s_path_node_position *output, long *output_sector);

/* Returns the set of a type for an object, or NONE. */
long __fastcall dynamic_firing_points_find(long owner, short type);

void __fastcall dynamic_firing_points_attach_actor(long record_index, long actor_index);

/* Returns the firing point that a dynamic reference names, or null if its slot is not in use. The set is
   in the low 15 bits of block_or_type. */
s_firing_position_definition_view *__stdcall dynamic_firing_points_get_entry(s_reference reference);

/* Tells whether an actor may use the firing points of an object: the object's root must be within 15 units
   of the actor and, unless ignore_speed is set, slower than 0.1. */
bool __fastcall dynamic_firing_points_can_attach(long actor_index, long object_index, bool ignore_speed);

/* Puts a firing point into a slot. */
bool __fastcall dynamic_firing_points_add_marker(
	long record_index, s_path_node_position const *point, short entry_index, short type, long sector_index,
	vector3f const *direction);

/* Finds up to capacity cover markers of an object and returns their number. They have three names, which
   give the types 2, 1 and 3 in this order. types may be null. */
short __stdcall dynamic_firing_points_collect_markers(
	long object_index, s_object_marker *markers, short *types, short capacity);

/* An actor in a vehicle (+0x26c) drops the owner. */
void __stdcall dynamic_firing_points_update_actor(long actor_index);

#endif
