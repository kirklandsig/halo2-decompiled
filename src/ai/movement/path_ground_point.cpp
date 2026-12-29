// @flags /O2 /Ob1 /Gr
/* Turns a point on the ground into a path point that moves with the object it lies on. */

#include "base_definitions.h"
#include "path_point_positions.h"
#include "path_ground_point.h"
#include "path_node_bindings.h"

/* Makes a path point from a ground contact and always returns true.
   The point is relative to the object's node if possible. Otherwise it stays in world space.
   The BSP key identifies the part of the object the contact hits.
   Its low byte selects the node unless the key is NONE. */
// @retail 0x210420
bool path_point_from_ground_contact(point3f const *point, long object_index, long bsp_key, s_path_node_position *node_point)
{
	if (object_index == NONE)
	{
		node_point->point = *point;
		node_point->binding_index = NONE;
		return true;
	}

	short binding_index = path_get_object_node_binding_index(object_index, bsp_key);

	if (binding_index == NONE)
	{
		node_point->point = *point;
		node_point->binding_index = binding_index;
		return true;
	}
	if (path_node_point_from_world(binding_index, point, &node_point->point))
	{
		node_point->binding_index = binding_index;
		return true;
	}
	node_point->point = *point;
	node_point->binding_index = NONE;
	return true;
}
