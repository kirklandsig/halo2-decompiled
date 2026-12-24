#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_default_placement.h"
// @flags /O2 /Ob1 /arch:SSE /Gr

real vector3f_normalize_get_length(vector3f *arg_0);
void __stdcall object_link_to_parent_node(long arg_0, long arg_1, short arg_2);

struct s_swarm_attachment_marker
{
    word node_index;
    byte field_2[0x3c - 2];
    vector3f forward;
    byte field_48[0x18];
    point3f position;
};
struct s_swarm_attachment_object { byte field_0[0x134]; long controller_type; byte field_138[2]; short ai_offset; };
struct s_swarm_pending_animation { byte field_0[0xa4]; bool has_pending_animation; byte field_a5[3]; long animation_name; long animation_mode; };

// Aligns a creature with a body marker, attaches it to the marker node and queues its animation.
// @retail 0x28f0e0
bool swarm_creature_attach_to_body(long arg_2, s_swarm_attachment_marker const *arg_1, vector3f const *arg_0, long arg_3)
{
    s_swarm_attachment_object *local_0 = (s_swarm_attachment_object *)object_get(arg_2);
    vector3f local_1;
    cross3f(&arg_1->forward, arg_0, &local_1);
    vector3f tangent;
    real magnitude = normalize_inline(&local_1);
    if (magnitude > 0.0f)
    {
        cross3f(&local_1, &arg_1->forward, &tangent);
        if (vector3f_normalize_get_length(&tangent) > 0.0f)
        {
            object_set_position_and_axes(arg_2, &arg_1->position, &tangent, &arg_1->forward, NULL, false);
            goto local_6;
        }
    }
    object_set_position_and_axes(arg_2, &arg_1->position, NULL, NULL, NULL, false);
local_6:
    object_link_to_parent_node(arg_3, arg_2, (short)(arg_1->node_index));
    s_object_header_view *header = &((s_object_header_view *)g_object_headers->data)[arg_2 & 0xffff];
    header->flags &= ~0x20;
    if (local_0->controller_type == 0)
    {
        s_swarm_pending_animation *local_5 = (s_swarm_pending_animation *)((byte *)local_0 + local_0->ai_offset);
        if (local_5)
        {
            local_5->has_pending_animation = true;
            local_5->animation_mode = 0x6000086;
            local_5->animation_name = 0x60005b6;
        }
    }
    return true;
}
