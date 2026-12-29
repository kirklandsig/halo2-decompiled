// @flags /O2 /arch:SSE /Gr
/* Find where an actor aims at a prop. A prop is an object or swarm the actor knows about.
   Use a marker on the current target or the stored torso position.
   A node binding lets the aim point move with an object such as a lift. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "globals.h"
#include "props.h"
#include "object_markers.h"
#include "path_point_positions.h"
#include "actor_target_point.h"
#include "ai_path_locations.h"
#include "object_queries.h"
#include "path_node_bindings.h"
#include "slot_handler.h"

// Return true if the search finds the requested marker and writes it to marker.
// Search the outermost parent even when the prop is a rider.
PRIVATE __forceinline bool actor_find_prop_marker(s_prop_ref *datum, long marker_name, s_object_marker *marker)
{
	long root_index = object_get_root(datum->object_index);
	return object_find_markers(root_index, marker_name, marker, 1, false);
}

// Find the prop's aim point and return true unless a requested path conversion fails.
// Use the current target's marker if available or the stored torso point otherwise.
// Both outputs are optional. A broken node binding returns false when the path point is
// requested. It copies the world point to each requested output and leaves binding_index unchanged.
// @retail 0x200110
bool actor_get_prop_aim_point(long actor_index, long prop_ref_index, point3f *world_point_out, s_path_node_position *path_point_out)
{
	// Taking the address keeps this output argument on the stack for the original compiler.
	s_path_node_position *const *path_point_reference = &path_point_out;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *datum = prop_ref_get(prop_ref_index);
	s_actor_object_observation *observation = prop_observation_get_from_ref(datum);
	short path_binding_index = NONE;
	if (*path_point_reference)
	{
		prop_update_path_location(prop_ref_index);
		path_binding_index = observation->binding_index;
	}

	point3f aim_point;
	s_object_marker marker;
	bool result;
	if (actor->has_checked_target_marker && prop_ref_index == actor->current_target_prop_ref_index &&
		actor->target_marker &&
		actor_find_prop_marker(datum, actor->target_marker, &marker))
	{
		aim_point = marker.matrix.position;
		result = true;
	}
	else
	{
		aim_point = prop_observation_get_from_ref(datum)->torso_marker_point;
		result = true;
	}

	if (world_point_out)
		*world_point_out = aim_point;
	if (*path_point_reference)
	{
		result = false;
		if (path_node_point_from_world((short)path_binding_index, &aim_point, &(*path_point_reference)->point))
		{
			(*path_point_reference)->binding_index = (short)path_binding_index;
			result = true;
		}
	}
	return result;
}
