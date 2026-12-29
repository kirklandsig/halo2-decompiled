/* Turns a point on the ground into a path point that moves with the object it lies on. */

#ifndef PATH_GROUND_POINT_H
#define PATH_GROUND_POINT_H

union point3f;
struct s_path_node_position;

/* Makes a path point from a ground contact in world space. The BSP key identifies the part of the object that
   the contact hits. Its low byte selects the object node that the point follows. binding_index identifies
   that node in g_path_node_bindings.
   If object_index or bsp_key is NONE, the lookup finds no binding or the conversion fails, the point stays
   in world space and binding_index is NONE. Always returns true. */
bool __fastcall path_point_from_ground_contact(
	point3f const *point, long object_index, long bsp_key, s_path_node_position *node_point);

#endif
