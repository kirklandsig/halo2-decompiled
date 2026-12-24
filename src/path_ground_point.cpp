// @flags /O2 /Ob1 /Gr
/* Turns a point on the ground into a path point that moves with the object it lies on. */

#include "base_definitions.h"
#include "slot_handler.h"

short path_get_object_node_index(long object_index, long a);
bool path_node_point_from_world(short output_index, point3f const *point, point3f *out);

/* Uses the low byte of marker to select the object's node unless marker is NONE. Stores the point
   relative to that node if the binding and conversion succeed, otherwise in world space. Always
   returns true. */
// @retail 0x210420
bool path_point_from_ground_contact(point3f const *point, long object_index, long marker, s_path_node_position *node_point)
{
	if (object_index == NONE)
	{
		node_point->point = *point;
		node_point->output_index = NONE;
		return true;
	}

	short output_index = path_get_object_node_index(object_index, marker);

	if (output_index == NONE)
	{
		node_point->point = *point;
		node_point->output_index = output_index;
		return true;
	}
	if (path_node_point_from_world(output_index, point, &node_point->point))
	{
		node_point->output_index = output_index;
		return true;
	}
	node_point->point = *point;
	node_point->output_index = NONE;
	return true;
}
