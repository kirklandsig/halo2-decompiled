/* Moves an object: sets its position and orientation, and its physics, nodes and clusters follow. */

#ifndef OBJECT_SET_PLACEMENT_H
#define OBJECT_SET_PLACEMENT_H

union point3f;
union vector3f;
struct s_location;

/* A null position leaves the object in place. */
bool __stdcall object_set_placement(
	long object_index, point3f const *position, vector3f const *forward, vector3f const *up,
	s_location const *location, bool update, bool physics, bool force, bool keep_partition);

#endif
