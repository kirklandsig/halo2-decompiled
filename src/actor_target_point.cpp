#include "base_definitions.h"
#include "globals.h"
#include "props.h"
#include "object_markers.h"
#include "path_point_positions.h"

// @flags /O2 /arch:SSE /Gr

void __stdcall prop_update_path_location(long arg_0);
long object_get_root(long arg_0);

PRIVATE __forceinline bool actor_find_prop_marker(s_prop_datum *arg_0, long arg_1, s_object_marker *arg_2)
{
    long local_0 = object_get_root(*(long *)((byte *)arg_0 + 0x20));
    return object_find_markers(local_0, arg_1, arg_2, 1, false);
}

// Uses the selected marker or the perceived target point and optionally returns a relative position.
// @retail 0x200110
bool actor_get_prop_aim_point(long arg_0, long arg_1, point3f *arg_2, s_path_node_position *arg_3)
{
    s_path_node_position *const *local_1 = &arg_3;
    byte *local_2 = g_4f55f0->data + (arg_0 & 0xffff) * 0x888;
    s_prop_datum *local_3 = prop_ref_get(arg_1);
    byte *local_4 = (byte *)prop_state_get_from_ref(local_3);
    short local_5 = NONE;
    if (*local_1)
    {
        prop_update_path_location(arg_1);
        local_5 = *(short *)(local_4 + 0x54);
    }
    point3f local_6;
    s_object_marker local_7;
    bool local_8;
    if (local_2[0x340] && arg_1 == *(long *)(local_2 + 0x338) &&
        *(long *)(local_2 + 0x33c) &&
        actor_find_prop_marker(local_3, *(long *)(local_2 + 0x33c), &local_7))
    {
        local_6 = local_7.matrix.position;
        local_8 = true;
    }
    else
    {
        local_6 = *(point3f *)((byte *)prop_state_get_from_ref(local_3) + 0x10);
        local_8 = true;
    }
    if (arg_2)
        *arg_2 = local_6;
    if (*local_1)
    {
        local_8 = false;
        if (path_node_point_from_world((short)local_5, &local_6, &(*local_1)->point))
        {
            (*local_1)->output_index = (short)local_5;
            local_8 = true;
        }
    }
    return local_8;
}
