/* Dynamic firing points: sets of up to 32 places around an object where actors can fight from, made while
   the game runs and shared by the actors that use them. A ring set surrounds the object. A cover set has
   its points offset from cover markers, named points with axes on a model. A parent or holder can
   supply the markers. */

#ifndef DYNAMIC_FIRING_POINTS_H
#define DYNAMIC_FIRING_POINTS_H

#include "base_definitions.h"
#include "path_point_positions.h"
#include "firing_position_ownership.h"

struct s_reference;
struct s_object_marker;

/* The two types of set */
enum { _dynamic_firing_set_rings = 0, _dynamic_firing_set_cover = 1 };

#define k_dynamic_firing_point_limit 32
#define k_dynamic_firing_set_index_mask 0x7fff /* the slot of a set in s_reference.block_or_type */

// The firing points around one object, the owner, shared by the actors counted in users.
// owner becomes NONE when the object is deleted.
// The set saves the root's ground point and the owner's world axes at creation. The validity check
// keeps these original values. The root is the owner's outermost parent, or the owner itself if it
// has no parent. A ground point bound to an object node moves with that node.
// A new set starts valid. After the first check, valid keeps the result from last_check_tick.
// cover_sides holds the side of its cover from which an actor at each point looks out (e_cover_side in
// firing_position_approaches.h). In a ring set it is _cover_side_none.
// For rings, count is the number of points accepted so far. For cover it stays at 32 so each
// marker keeps its slot number. The active bits mark slots that hold firing points.
// Cover requires a collision leaf with a cluster. For rings, a missing leaf leaves the
// stored cluster index unchanged. A fresh slot starts at zero and passes the check.
struct s_dynamic_firing_set
{
	short salt;
	short type; /* _dynamic_firing_set_rings or _dynamic_firing_set_cover */
	long owner;
	short count;
	short users;
	s_path_node_position point; /* the root's ground point */
	vector3f up;
	vector3f forward;
	long sector_index;
	bool valid;
	byte unknown39[3];
	long last_check_tick;
	dword active[1];
	s_firing_position_definition_view entries[k_dynamic_firing_point_limit];
	short cover_sides[k_dynamic_firing_point_limit];
};
CHECK_SIZE(s_dynamic_firing_set, 0x484);
CHECK_OFFSET(s_dynamic_firing_set, owner, 4);
CHECK_OFFSET(s_dynamic_firing_set, point, 0xc);
CHECK_OFFSET(s_dynamic_firing_set, sector_index, 0x34);
CHECK_OFFSET(s_dynamic_firing_set, active, 0x40);
CHECK_OFFSET(s_dynamic_firing_set, entries, 0x44);
CHECK_OFFSET(s_dynamic_firing_set, cover_sides, 0x444);

/* Takes the actor off its set, which it must have, and releases its claims on positions. The actor keeps the owner.
   The last user frees the set. */
void __fastcall dynamic_firing_points_detach_actor(long actor_index);

/* Sets the object whose firing points the actor uses, or NONE. A change takes the actor off its old set. */
void __fastcall dynamic_firing_points_set_owner(long actor_index, long owner_index = NONE);

/* Makes a cover set of 32 empty slots for an object and returns its index, or NONE if creation fails.
   The object's first AI property must allow cover. The root object must have a ground sector
   and the pool must have a free slot. The root is the object's outermost parent, or the
   object itself if it has no parent. */
long __fastcall dynamic_firing_points_create_cover(long object_index);

/* Turns a cover marker into a firing point and returns true if the horizontal path to it from the root's
   saved ground point tests clear. The path point uses the coordinates of that ground point, which are
   relative to an object node or in world space. Returns false for a ring set. An invalid starting sector
   counts as clear, so the caller has to reject the ending sectors NONE and k_pathfinding_invalid_index.
   Success gives the path point, ending sector and optional world point. Failure can change output.
   cover_side (e_cover_side) must be right, left or center. The marker's up axis points away from the target, so its
   left axis is on the left of an actor facing the target. _cover_side_right steps 0.25 world units along the
   horizontal left axis, _cover_side_left as far against it and _cover_side_center not at all, but even the
   center needs that axis. All three add 0.15 times the horizontal part of the up axis. */
bool __fastcall dynamic_firing_points_project_marker(
	long set_index, s_object_marker const *marker, short cover_side, point3f *output_world_point,
	s_path_node_position *output, long *output_sector);

/* Returns the index of the first set of this type for the object, or NONE. */
long __fastcall dynamic_firing_points_find(long owner, short type);

/* Counts the actor as a user unless already attached to this set. The caller releases any old set. */
void __fastcall dynamic_firing_points_attach_actor(long set_index, long actor_index);

/* Returns the referenced firing point, or null for an out-of-range or inactive slot.
   The low 15 bits of block_or_type must name a live set. */
s_firing_position_definition_view *__stdcall dynamic_firing_points_get_entry(s_reference reference);

/* Tells whether an actor may use the firing points around an object.
   The root object's bounds center must be less than 15 world units from the actor.
   Its speed must be below 0.1 world units per second unless ignore_speed is set.
   An object_index of NONE fails. Any other index must name a live object. */
bool __fastcall dynamic_firing_points_can_attach(long actor_index, long object_index, bool ignore_speed);

/* Puts a standing position into a slot of the set and returns true if the slot now holds a point.
   Leaves an occupied slot unchanged. A cover_side of right, left or center marks the point as cover.
   A null direction gives zero yaw and pitch. Returns false for an index outside [0, 31].
   For a new point, the game checks the collision tree 0.05 units above the point.
   It returns false if it finds no leaf or the leaf identifies no region of the level (cluster). */
bool __fastcall dynamic_firing_points_add_marker(
	long set_index, s_path_node_position const *point, short entry_index, short cover_side, long sector_index,
	vector3f const *direction);

/* Collects up to capacity cover markers of an object and returns their number. The left ones come first,
   then right and center. cover_sides receives the side of each marker (e_cover_side) and may be null.
   Provide at least one slot even at zero capacity. Failed searches write an uncounted
   fallback in the next free slot. */
short __stdcall dynamic_firing_points_collect_markers(
	long object_index, s_object_marker *markers, short *cover_sides, short capacity);

/* Checks the set that the actor uses or, without one, tries to attach the actor to rings around its owner object.
   A new attachment skips the check and adds eight seconds to the squad reassignment timer.
   Failure detaches the actor. Passing the attachment test resets the failure count,
   so a failed allocation or set check counts as one tick.
   After more than five seconds of failures, the actor drops the owner and clears the timer.
   An actor in a vehicle drops the owner immediately. */
void __stdcall dynamic_firing_points_update_actor(long actor_index);

/* Clears the deleted object from the sets of dynamic firing points it owned. */
void __fastcall dynamic_firing_points_on_object_deleted(long object_index);

#endif
