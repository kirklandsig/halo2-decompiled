// @flags /O2 /Ob1 /Gr
/* PATH_GROUND_POINT.CPP: a node point from an object's marker (outside
   function; path_find_root_ground_point's only callee among the node point helpers of
   vocalization_selection.cpp) */

#include "base_definitions.h"
#include "slot_handler.h"

short path_get_object_node_index(long object_index, long a); /* vocalization_selection.cpp */
bool path_node_point_from_world(short output_index, point3f const *point, point3f *out); /* vocalization_selection.cpp */

/* the point relative to the object's output when it has one, otherwise the
   point itself */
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
