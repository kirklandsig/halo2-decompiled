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
#include "actor_props.h"

/* finds a marker on the outermost parent of the prop's object */
PRIVATE __forceinline bool actor_find_prop_marker(s_prop_datum *datum, long marker_name, s_object_marker *marker)
{
    long root_index = object_get_root(*(long *)((byte *)datum + 0x20));
    return object_find_markers(root_index, marker_name, marker, 1, false);
}

// Uses the current target's marker from actor_select_target_marker if available, else the stored torso
// point. Both outputs are optional. Only conversion to path coordinates can fail, in which case
// world_point_out still receives the aim point. A binding makes the path point relative to an object node.
// @retail 0x200110
bool actor_get_prop_aim_point(long actor_index, long prop_ref_index, point3f *world_point_out, s_path_node_position *path_point_out)
{
    s_path_node_position *const *path_point_reference = &path_point_out;
    s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
    s_prop_datum *datum = prop_ref_get(prop_ref_index);
    byte *state = (byte *)prop_state_get_from_ref(datum);
    short path_output_index = NONE;
    if (*path_point_reference)
    {
        prop_update_path_location(prop_ref_index);
        path_output_index = *(short *)(state + 0x54);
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
        aim_point = *(point3f *)((byte *)prop_state_get_from_ref(datum) + 0x10);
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
