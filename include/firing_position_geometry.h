/* Facing and cover at a firing position, including positions on moving objects. */

#ifndef FIRING_POSITION_GEOMETRY_H
#define FIRING_POSITION_GEOMETRY_H

union vector3f;
struct s_reference;
struct s_pathfinding_data;
struct s_firing_position_source_record;
union point3f;

/* Requires a valid reference. Converts yaw and pitch from the supporting object's frame to world
   space and returns whether the transform succeeded. Flag 0x80 always gives world up. */
bool __fastcall firing_position_get_world_facing(vector3f *facing, s_reference reference);

/* Projects the position onto the edge. Returns true if it snaps to a marked end less than 0.4 units
   along the edge. An optional world direction selects the end and rejects approaches from behind.
   An invalid edge, a missing horizontal normal or a direction from behind leaves the outputs untouched.
   After projection the optional point and normal are in edge coordinates, even on a miss. The optional
   side is then 0 for a miss, 1 for the start or 2 for the end. Without a direction either hit reports 2. */
bool __fastcall firing_position_find_cover_corner(
	long edge_index, s_pathfinding_data *pathfinding, s_firing_position_source_record *definition,
	vector3f const *direction, point3f *point, vector3f *normal, char *side);

#endif
