#include "base_definitions.h"
#include "ai_actor.h"

// @flags /O2 /arch:SSE /Gr

struct s_follow_search_state;
struct s_actor_retreat_route
{
    short forced_retreat_ticks;
    byte field_2;
    bool needs_new_position;
    s_reference destination_reference;
    bool can_reuse_position;
    bool has_given_up;
    bool has_reached_safety;
    byte field_b[5];
    long threat_actor_index;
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
    if (local_1->threat_actor_index == NONE && local_0->threat_prop_index == NONE)
        goto local_3;
    if (REFERENCE_EQUAL(local_1->destination_reference, g_firing_position_none))
    {
        local_1->needs_new_position = true;
        goto local_4;
    }
    if (REFERENCE_EQUAL(local_0->claimed_firing_position, g_firing_position_none))
    {
        local_1->destination_reference = g_firing_position_none;
        local_1->needs_new_position = true;
        goto local_4;
    }
    if (actor_has_reached_retreat_position(arg_0))
    {
        if (local_1->forced_retreat_ticks != 0)
        {
            local_1->needs_new_position = true;
            goto local_4;
        }
        if (actor_behavior_retreat_priority(arg_0) > 0)
        {
            local_1->needs_new_position = true;
            goto local_4;
        }
        local_1->destination_reference = local_0->claimed_firing_position;
        local_1->can_reuse_position = local_0->can_reuse_firing_position;
        local_1->has_reached_safety = true;
        local_1->needs_new_position = false;
    }
local_4:
    if (local_0->can_update_path && !local_1->has_reached_safety)
    {
        if (!REFERENCE_EQUAL(local_1->destination_reference, g_firing_position_none) && local_1->forced_retreat_ticks == 0 &&
            actor_retreat_position_is_exposed(arg_0, (s_follow_search_state *)local_1))
        {
            local_1->destination_reference = g_firing_position_none;
            local_1->needs_new_position = true;
        }
        if (local_1->needs_new_position)
        {
            actor_find_retreat_position(arg_0, (s_follow_search_state *)local_1);
            if (REFERENCE_EQUAL(local_1->destination_reference, g_firing_position_none))
                local_1->has_given_up = true;
        }
    }
    if (!local_1->has_given_up)
        return local_2;
local_3:
    return 0;
}
#pragma inline_depth(255)
