/* Turns a point on the ground into a path point that moves with the object it lies on. */

#ifndef PATH_GROUND_POINT_H
#define PATH_GROUND_POINT_H

union point3f;
struct s_path_node_position;

/* Makes a path point from a point in the world where something touches the ground. If that is on an object, the path
   point is relative to one of its nodes. The BSP key names the part of the object that was hit, and its low byte selects
   the node unless the key is NONE. If the node has no binding or the conversion fails, the point stays in world space.
   Always returns true. */
bool __fastcall path_point_from_ground_contact(
	point3f const *point, long object_index, long bsp_key, s_path_node_position *node_point);

#endif
