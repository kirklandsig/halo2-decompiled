/* Moves and turns an object, optionally updating its physics bodies, nodes, bounds and map clusters. */

#ifndef OBJECT_SET_PLACEMENT_H
#define OBJECT_SET_PLACEMENT_H

union point3f;
union vector3f;
struct s_location;

/* Sets an object's position and orientation and returns true if the position is accepted or omitted.
   A null position or forward leaves that part unchanged. A new forward requires up. Returns false only
   for a position outside [-32768, 32768] on any axis of an unparented object. That position is not
   stored, but the other updates still run.
   update refreshes nodes and bounds. physics asks the bodies to follow. A machine's bodies follow only
   with force. A character's body never follows while an animation moves it (point tracking). With its
   rotation locked it ignores a turn without a position. A rejected position counts as given here.
   Unless keep_partition is set, an object in clusters leaves and rejoins them. Even with keep_partition,
   updating the bounds can renew cluster membership without a supplied location. A null location makes the
   game try the bounding sphere's center, then the object's position. Rejoining can mark the object for deletion. */
bool __stdcall object_set_placement(
	long object_index, point3f const *position, vector3f const *forward, vector3f const *up,
	s_location const *location, bool update, bool physics, bool force, bool keep_partition);

#endif
