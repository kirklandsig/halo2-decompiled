// @flags /O2 /arch:SSE /Gr
/* The point of a prop at which an actor aims. */

#include "base_definitions.h"
#include "globals.h"
#include "props.h"
#include "object_markers.h"
#include "path_point_positions.h"

void __stdcall prop_update_path_location(long prop_index);
long object_get_root(long object_index);

/* finds a marker on the outermost parent of the prop's object */
PRIVATE __forceinline bool actor_find_prop_marker(s_prop_datum *datum, long marker_name, s_object_marker *marker)
{
    long root_index = object_get_root(*(long *)((byte *)datum + 0x20));
    return object_find_markers(root_index, marker_name, marker, 1, false);
}

// Gives the point at which to aim at a prop: the marker that actor_select_target_marker chose, if the prop
// is the current target, otherwise the torso point of the prop's state. path_point_out, which is optional
// like world_point_out, gets the point relative to the moving object that the prop stands on. Returns false
// only if that conversion fails.
// @retail 0x200110
bool actor_get_prop_aim_point(long actor_index, long prop_index, point3f *world_point_out, s_path_node_position *path_point_out)
{
    s_path_node_position *const *path_point_reference = &path_point_out;
    byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
    s_prop_datum *datum = prop_ref_get(prop_index);
    byte *state = (byte *)prop_state_get_from_ref(datum);
    short path_output_index = NONE;
    if (*path_point_reference)
    {
        prop_update_path_location(prop_index);
        path_output_index = *(short *)(state + 0x54);
    }
    point3f aim_point;
    s_object_marker marker;
    bool result;
    if (actor[0x340] && prop_index == *(long *)(actor + 0x338) &&
        *(long *)(actor + 0x33c) &&
        actor_find_prop_marker(datum, *(long *)(actor + 0x33c), &marker))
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
