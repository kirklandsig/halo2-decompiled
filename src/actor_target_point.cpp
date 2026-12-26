// @flags /O2 /arch:SSE /Gr
/* The point of a prop at which an actor aims. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "globals.h"
#include "props.h"
#include "object_markers.h"
#include "path_point_positions.h"
#include "actor_target_point.h"
#include "ai_path_locations.h"
#include "object_queries.h"
#include "vocalization_selection.h"
#include "slot_handler.h"

// Look for the marker on the outermost parent, even when the prop is a rider.
PRIVATE __forceinline bool actor_find_prop_marker(s_prop_datum *datum, long marker_name, s_object_marker *marker)
{
	long root_index = object_get_root(datum->object_index);
	return object_find_markers(root_index, marker_name, marker, 1, false);
}

// Uses the current target's marker from actor_select_target_marker if available, else the stored torso
// point. Both outputs are optional. With no node binding the path point is in world coordinates.
// A broken binding returns false and copies the world point to both requested outputs, leaving
// the path point's output_index unchanged.
// @retail 0x200110
bool actor_get_prop_aim_point(long actor_index, long prop_ref_index, point3f *world_point_out, s_path_node_position *path_point_out)
{
	// Taking the address keeps this output argument on the stack for the original compiler.
	s_path_node_position *const *path_point_reference = &path_point_out;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	s_actor_object_observation *observation = prop_state_get_from_ref(datum);
	short path_output_index = NONE;
	if (*path_point_reference)
	{
		prop_update_path_location(prop_ref_index);
		path_output_index = observation->output_index;
	}

	point3f aim_point;
	s_object_marker marker;
	bool result;
	if (actor->target_marker_flag && prop_ref_index == actor->prop_ref_index &&
		actor->target_marker &&
		actor_find_prop_marker(datum, actor->target_marker, &marker))
	{
		aim_point = marker.matrix.position;
		result = true;
	}
	else
	{
		aim_point = prop_state_get_from_ref(datum)->torso_marker_point;
		result = true;
	}

	if (world_point_out)
		*world_point_out = aim_point;
	if (*path_point_reference)
	{
		result = false;
		if (path_node_point_from_world((short)path_output_index, &aim_point, &(*path_point_reference)->point))
		{
			(*path_point_reference)->output_index = (short)path_output_index;
			result = true;
		}
	}
	return result;
}
