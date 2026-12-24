// @flags /O2 /arch:SSE /Gr
/* The decision of a retreating actor (behavior type 0x3a) whether it needs another position to run to and
   whether the retreat goes on. */

#include "base_definitions.h"
#include "ai_actor.h"

struct s_follow_search_state;

/* The retreat behavior's data in its slot, from +0xc on. actor_find_retreat_position fills in the destination
   through its own view of the same bytes, s_follow_search_state. */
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

bool actor_has_reached_retreat_position(long actor_index);
short __stdcall actor_behavior_retreat_priority(long actor_index);
bool actor_retreat_position_is_exposed(long actor_index, s_follow_search_state *search_state);
void actor_find_retreat_position(long actor_index, s_follow_search_state *state);

#pragma inline_depth(0)
// Runs the retreat. The actor needs a new position when it has none, when it lost its claim on it, when the
// threat can see it, or when it has arrived and is still in danger or its forced time is not over. An actor
// that arrives in safety stays there. Returns 1 to go on, or 0 when nothing threatens the actor or no
// position was found. The plain pool lookup, the jumps and the pragma match the original's code.
// @retail 0x1aff10
long __stdcall actor_behavior_retreat_move(long actor_index, s_slot *slot)
{
    long result = 1;
    s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
    s_actor_retreat_route *route = (s_actor_retreat_route *)((byte *)slot + 0xc);
    if (route->threat_actor_index == NONE && actor->threat_prop_index == NONE)
        goto stop_retreat;
    if (REFERENCE_EQUAL(route->destination_reference, g_firing_position_none))
    {
        route->needs_new_position = true;
        goto update_position;
    }
    if (REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
    {
        route->destination_reference = g_firing_position_none;
        route->needs_new_position = true;
        goto update_position;
    }
    if (actor_has_reached_retreat_position(actor_index))
    {
        if (route->forced_retreat_ticks != 0)
        {
            route->needs_new_position = true;
            goto update_position;
        }
        if (actor_behavior_retreat_priority(actor_index) > 0)
        {
            route->needs_new_position = true;
            goto update_position;
        }
        route->destination_reference = actor->claimed_firing_position;
        route->can_reuse_position = actor->can_reuse_firing_position;
        route->has_reached_safety = true;
        route->needs_new_position = false;
    }
update_position:
    if (actor->can_update_path && !route->has_reached_safety)
    {
        if (!REFERENCE_EQUAL(route->destination_reference, g_firing_position_none) && route->forced_retreat_ticks == 0 &&
            actor_retreat_position_is_exposed(actor_index, (s_follow_search_state *)route))
        {
            route->destination_reference = g_firing_position_none;
            route->needs_new_position = true;
        }
        if (route->needs_new_position)
        {
            actor_find_retreat_position(actor_index, (s_follow_search_state *)route);
            if (REFERENCE_EQUAL(route->destination_reference, g_firing_position_none))
                route->has_given_up = true;
        }
    }
    if (!route->has_given_up)
        return result;
stop_retreat:
    return 0;
}
#pragma inline_depth(255)
