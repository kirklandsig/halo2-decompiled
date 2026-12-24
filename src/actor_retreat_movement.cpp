#include "base_definitions.h"
#include "ai_actor.h"

// @flags /O2 /arch:SSE /Gr

struct s_follow_search_state;
struct s_actor_retreat_route
{
    short field_0;
    byte field_2;
    bool field_3;
    s_reference field_4;
    bool field_8;
    bool field_9;
    bool field_a;
    byte field_b[5];
    long field_10;
};

bool actor_has_reached_retreat_position(long arg_0);
short __stdcall actor_behavior_retreat_priority(long arg_0);
bool actor_retreat_position_is_exposed(long arg_0, s_follow_search_state *arg_1);
void actor_find_retreat_position(long arg_0, s_follow_search_state *arg_1);

#pragma inline_depth(0)
// Replaces a missing or exposed destination and finishes the retreat when safe or out of choices.
// @retail 0x1aff10
long __stdcall actor_behavior_retreat_move(long arg_0, s_slot *arg_1)
{
    long local_2 = 1;
    s_actor_view *local_0 = (s_actor_view *)(g_actors->data + (arg_0 & 0xffff) * sizeof(s_actor_view));
    s_actor_retreat_route *local_1 = (s_actor_retreat_route *)((byte *)arg_1 + 0xc);
    if (local_1->field_10 == NONE && local_0->unknown344 == NONE)
        goto local_3;
    if (REFERENCE_EQUAL(local_1->field_4, g_firing_position_none))
    {
        local_1->field_3 = true;
        goto local_4;
    }
    if (REFERENCE_EQUAL(local_0->unknown418, g_firing_position_none))
    {
        local_1->field_4 = g_firing_position_none;
        local_1->field_3 = true;
        goto local_4;
    }
    if (actor_has_reached_retreat_position(arg_0))
    {
        if (local_1->field_0 != 0)
        {
            local_1->field_3 = true;
            goto local_4;
        }
        if (actor_behavior_retreat_priority(arg_0) > 0)
        {
            local_1->field_3 = true;
            goto local_4;
        }
        local_1->field_4 = local_0->unknown418;
        local_1->field_8 = local_0->unknown3f0;
        local_1->field_a = true;
        local_1->field_3 = false;
    }
local_4:
    if (local_0->unknown040 && !local_1->field_a)
    {
        if (!REFERENCE_EQUAL(local_1->field_4, g_firing_position_none) && local_1->field_0 == 0 &&
            actor_retreat_position_is_exposed(arg_0, (s_follow_search_state *)local_1))
        {
            local_1->field_4 = g_firing_position_none;
            local_1->field_3 = true;
        }
        if (local_1->field_3)
        {
            actor_find_retreat_position(arg_0, (s_follow_search_state *)local_1);
            if (REFERENCE_EQUAL(local_1->field_4, g_firing_position_none))
                local_1->field_9 = true;
        }
    }
    if (!local_1->field_9)
        return local_2;
local_3:
    return 0;
}
#pragma inline_depth(255)
