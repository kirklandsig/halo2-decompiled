/* Turns a point on the ground into a path point that moves with the object it lies on. */

#ifndef PATH_GROUND_POINT_H
#define PATH_GROUND_POINT_H

union point3f;
struct s_path_node_position;

/* Uses the low byte of the BSP key to select the object's node unless the key is NONE. Stores the point relative
   to that node if the binding and conversion succeed, otherwise in world space. Always returns true. */
bool __fastcall path_point_from_ground_contact(
	point3f const *point, long object_index, long bsp_key, s_path_node_position *node_point);

#endif
