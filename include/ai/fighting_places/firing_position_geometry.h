/* Facing and cover at a firing position, including positions on moving objects.
   An s_reference names one position, either in a scenario zone or in a set of positions around an object. */

#ifndef FIRING_POSITION_GEOMETRY_H
#define FIRING_POSITION_GEOMETRY_H

union vector3f;
struct s_reference;
struct s_pathfinding_data;
struct s_firing_position_source_record;
union point3f;

/* Writes the firing position's world direction and returns true if the conversion succeeds.
   The caller must supply a valid reference. Yaw and pitch are relative to the supporting object,
   if any. With k_firing_position_faces_up_flag (0x80) set in flags_low, the function always
   writes world up and succeeds. */
bool __fastcall firing_position_get_world_facing(vector3f *facing, s_reference reference);

/* Projects the firing position onto the edge and returns true if the projection snaps to a marked corner.
   The projection must be less than 0.4 units from that corner along the edge.
   The optional world direction selects the start if its horizontal component along the edge
   points toward the first vertex. A zero or opposite component selects the end.
   Without a direction the function tries both ends in order.
   An invalid edge, a missing horizontal normal or a direction that opposes the edge normal leaves
   the outputs untouched.
   After projection the optional point and normal are in edge coordinates, even on a miss. The optional
   side is then 0 for a miss, 1 for the start or 2 for the end. For an actor in cover the start is on the
   right and the end on the left. Without a direction either hit reports 2. */
bool __fastcall firing_position_find_cover_corner(
	long edge_index, s_pathfinding_data *pathfinding, s_firing_position_source_record *definition,
	vector3f const *direction, point3f *point, vector3f *normal, char *side);

#endif
