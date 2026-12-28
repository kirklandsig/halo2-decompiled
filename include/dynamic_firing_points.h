/* Dynamic firing points: sets of up to 32 places around an object where actors can fight from, made while
   the game runs and shared by the actors that use them. */

#ifndef DYNAMIC_FIRING_POINTS_H
#define DYNAMIC_FIRING_POINTS_H

#include "base_definitions.h"
#include "path_point_positions.h"
#include "firing_position_ownership.h"

struct s_reference;
struct s_object_marker;

enum { _dynamic_firing_set_rings = 0, _dynamic_firing_set_cover = 1 };

#define k_dynamic_firing_point_limit 32
#define k_dynamic_firing_set_index_mask 0x7fff

// The set saves the root's ground point and the owner's world axes.
// A bound ground point moves with its node.
// For rings, count is the number of points accepted so far. For cover it stays at 32 so each
// marker keeps its slot number. The active bits mark slots that hold firing points.
// Cover requires a collision leaf with a cluster. For rings, a missing leaf leaves the
// stored cluster index unchanged. A fresh slot starts at zero and passes the check.
struct s_dynamic_firing_set
{
	short salt;
	short type;
	long owner;
	short count;
	short users;
	s_path_node_position point;
	vector3f up;
	vector3f forward;
	long sector_index;
	bool valid;
	byte unknown39[3];
	long last_check_tick;
	dword active[1];
	s_firing_position_definition_view entries[k_dynamic_firing_point_limit];
	short marker_types[k_dynamic_firing_point_limit];
};
CHECK_SIZE(s_dynamic_firing_set, 0x484);
CHECK_OFFSET(s_dynamic_firing_set, owner, 4);
CHECK_OFFSET(s_dynamic_firing_set, point, 0xc);
CHECK_OFFSET(s_dynamic_firing_set, sector_index, 0x34);
CHECK_OFFSET(s_dynamic_firing_set, active, 0x40);
CHECK_OFFSET(s_dynamic_firing_set, entries, 0x44);
CHECK_OFFSET(s_dynamic_firing_set, marker_types, 0x444);

/* Releases the attached actor's claims and drops its set, keeping the owner. The last user frees the set. */
void __fastcall dynamic_firing_points_detach_actor(long actor_index);

/* Sets the object whose firing points the actor uses, or NONE. A change takes the actor off its old set. */
void __fastcall dynamic_firing_points_set_owner(long actor_index, long owner_index = NONE);

/* Returns the index of a new set of 32 empty cover slots, or NONE if creation fails.
   The object's first AI property must allow cover. The root object must have a ground sector
   and the pool must have a free slot. The root is the object's outermost parent, or the
   object itself if it has no parent. */
long __fastcall dynamic_firing_points_create_cover(long object_index);

/* Projects a cover marker into the root's saved ground coordinates and returns true if the horizontal path
   from the saved ground point tests clear. An invalid starting sector counts as clear, so reject ending
   sectors NONE and 0xffff. Success gives the path point, ending sector and optional world point.
   Failure can change output. All poses require the marker's horizontal left axis. Right (1) steps 0.25
   world units along it, left (2) steps as far against it and center (3) has no side offset.
   All three add 0.15 times the horizontal part of the marker's up axis. */
bool __fastcall dynamic_firing_points_project_marker(
	long record_index, s_object_marker const *marker, short pose, point3f *output_world_point,
	s_path_node_position *output, long *output_sector);

/* Returns the index of the first set for this object and type (0 for rings, 1 for cover), or NONE. */
long __fastcall dynamic_firing_points_find(long owner, short type);

/* Counts the actor as a user unless already attached to this set. The caller releases any old set. */
void __fastcall dynamic_firing_points_attach_actor(long record_index, long actor_index);

/* Returns the referenced firing point, or null for an out-of-range or inactive slot.
   The low 15 bits of block_or_type must name a live set. */
s_firing_position_definition_view *__stdcall dynamic_firing_points_get_entry(s_reference reference);

/* Returns true if the actor passes the distance test and either the root object passes
   the speed test or ignore_speed is set.
   The root object's bounds center must be less than 15 world units from the actor.
   Its speed must be below 0.1 world units per second unless ignore_speed is set.
   An object_index of NONE fails. Any other index must name a live object. */
bool __fastcall dynamic_firing_points_can_attach(long actor_index, long object_index, bool ignore_speed);

/* Returns true if it adds a standing position or the slot is already occupied.
   Leaves an occupied slot unchanged. Poses 1 through 3 mark cover. A null direction gives
   zero yaw and pitch. Returns false for an index outside [0, 31].
   For a new point, the game checks the collision tree 0.05 units above the point.
   It returns false if it finds no leaf or the leaf identifies no region of the level (cluster). */
bool __fastcall dynamic_firing_points_add_marker(
	long record_index, s_path_node_position const *point, short entry_index, short pose, long sector_index,
	vector3f const *direction);

/* Collects up to capacity cover markers and returns their number. Left poses (2) come first,
   then right (1) and center (3). types receives the pose of each marker and may be null.
   Provide at least one slot even at zero capacity. Failed searches write an uncounted
   fallback in the next free slot. */
short __stdcall dynamic_firing_points_collect_markers(
	long object_index, s_object_marker *markers, short *types, short capacity);

/* Checks the current set or tries to attach the actor to rings around the owner.
   A new attachment skips the check and adds eight seconds to the squad reassignment timer.
   Failure detaches the actor. Passing the attachment test resets the failure count,
   so a failed allocation or set check counts as one tick.
   After more than five seconds of failures, the actor drops the owner and clears the timer.
   An actor in a vehicle drops the owner immediately. */
void __stdcall dynamic_firing_points_update_actor(long actor_index);

/* Clears the deleted object from the sets of dynamic firing points it owned. */
void __fastcall dynamic_firing_points_on_object_deleted(long object_index);

#endif
