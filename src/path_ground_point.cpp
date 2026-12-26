// @flags /O2 /Ob1 /Gr
/* Turns a point on the ground into a path point that moves with the object it lies on. */

#include "base_definitions.h"
#include "path_point_positions.h"
#include "path_ground_point.h"
#include "vocalization_selection.h"

/* Uses the low byte of the ground contact's BSP key to select the object's node unless the key is NONE.
   Stores the point
   relative to that node if the binding and conversion succeed, otherwise in world space. Always
   returns true. */
// @retail 0x210420
bool path_point_from_ground_contact(point3f const *point, long object_index, long bsp_key, s_path_node_position *node_point)
{
	if (object_index == NONE)
	{
		node_point->point = *point;
		node_point->output_index = NONE;
		return true;
	}

	short binding_index = path_get_object_node_index(object_index, bsp_key);

	if (binding_index == NONE)
	{
		node_point->point = *point;
		node_point->output_index = binding_index;
		return true;
	}
	if (path_node_point_from_world(binding_index, point, &node_point->point))
	{
		node_point->output_index = binding_index;
		return true;
	}
	node_point->point = *point;
	node_point->output_index = NONE;
	return true;
}
