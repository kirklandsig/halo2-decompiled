// @flags /O2 /arch:SSE /Gr
/* Decides for a retreating actor (_behavior_retreat in actor_behavior.h) whether it needs another position
   to run to and whether the retreat goes on. */

#include "base_definitions.h"
#include "actor_behavior.h"
#include "actor_retreat_movement.h"
#include "actor_behavior_retreat.h"
#include "actor_behavior_retreat_start.h"

#pragma inline_depth(0)
// Updates the actor's retreat destination and returns 1 while the retreat goes on, 0 to stop it.
// Forced retreat skips the exposure test.
// The move stops if the actor has neither a current threat nor a remembered threat actor, or if the search fails.
// At safety, actor_behavior_retreat_evaluate ends the retreat. The lookup, jumps and pragma match the
// original's code.
// @retail 0x1aff10
long __stdcall actor_behavior_retreat_move(long actor_index, s_slot *slot)
{
	long result = 1;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	// The retreat slot holds its route immediately after the behavior header.
	s_actor_retreat_route *route = &((s_retreat_slot_state *)slot)->route;
	if (route->threat_actor_index == NONE && actor->threat_prop_ref_index == NONE)
		goto stop_retreat;

	// A destination is useful only while the actor still holds the claim.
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

	// On arrival, keep running while forced or while the actor sees a threat it can remember.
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
	// Once the minimum time expires, reject destinations exposed to the threat.
	if (actor->can_update_path && !route->has_reached_safety)
	{
		if (!REFERENCE_EQUAL(route->destination_reference, g_firing_position_none) && route->forced_retreat_ticks == 0 &&
			actor_retreat_position_is_exposed(actor_index, route))
		{
			route->destination_reference = g_firing_position_none;
			route->needs_new_position = true;
		}
		if (route->needs_new_position)
		{
			actor_find_retreat_position(actor_index, route);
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
