/* The way a firing position faces, and the corner of a pathfinding edge near it that an actor can use as
   cover. */

#ifndef FIRING_POSITION_GEOMETRY_H
#define FIRING_POSITION_GEOMETRY_H

union vector3f;
struct s_reference;
struct s_pathfinding_data;
struct s_firing_position_source_record;
union point3f;

/* Turns the stored yaw and pitch into a world direction. A position with flag 0x80 faces straight up. The
   angles are relative to the object that the position is on, if any. */
bool __fastcall firing_position_get_world_facing(vector3f *vector, s_reference reference);

/* Looks for a marked corner less than 0.4 units along the edge from the nearest point to the position. */
bool __fastcall firing_position_find_cover_corner(
	long index, s_pathfinding_data *pathfinding, s_firing_position_source_record *definition,
	vector3f const *direction, point3f *point, vector3f *normal, char *side);

#endif
