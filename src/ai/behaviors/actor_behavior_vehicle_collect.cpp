// @flags /O2 /arch:SSE /Gr
// Decides when a driver looking for a gunner stops driving toward an ally who is on foot.
// The driver proposes vehicle entry for the invitations, but a seated driver fails its join test.
// This file holds only the evaluate callback of the behavior.
// Its handler, priority, start, move and control callbacks are in actor_behavior_vehicle_crew.cpp.
// The shared callback that clears the ally index is in actor_behavior_deploy_weapon.cpp.

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_vehicle_slots.h"
#include "ai_actor.h"
#include "actor_behavior.h"
#include "actor_behavior_vehicle_collect.h"
#include "actor_behavior_vehicle_crew.h"
#include "actor_movement_goals.h"

#define k_pickup_clearance_radii 2.0f

// Decides whether to keep approaching the ally, abandon the pickup or switch to vehicle entry.
// A missing ally or lost pickup priority ends the pickup. Once the approach starts,
// missing vehicle settings also end it. Within twice the clearance radius the driver
// requests a halt and passes its own vehicle to the next behavior without choosing a seat.
// @retail 0x1bc850
short __stdcall actor_behavior_vehicle_collect_evaluate(long actor_index, s_slot *slot, s_slot *next)
{
	short result = g_actor_behavior_result_continue;
	s_vehicle_collect_slot *state = (s_vehicle_collect_slot *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (state->ally_index == NONE || !actor_behavior_vehicle_collect_priority(actor_index))
		result = g_actor_behavior_result_none;
	else if (state->has_started_approach)
	{
		s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index,
			ai_object_get(actor->vehicle_index)->definition_index);
		if (settings)
		{
			if (distance3d(&actor->position, &actor_get(state->ally_index)->position) <
				settings->clearance_radius * k_pickup_clearance_radii)
			{
				s_vehicle_entry_slot *request = (s_vehicle_entry_slot *)next;

				actor_hold_position(actor_index);
				long vehicle_index = actor->vehicle_index;
				request->selection.near_radius = k_invited_vehicle_near_radius;
				request->selection.seat_index = NONE;
				request->selection.far_radius = k_invited_vehicle_far_radius;
				request->selection.object_index = vehicle_index;
				request->selection.flags |= (long)k_entry_check_range_flag | (long)k_entry_may_switch_flag |
					(long)k_entry_has_vehicle_flag;
				result = _behavior_vehicle_enter;
			}
		}
		else
			result = g_actor_behavior_result_none;
	}
	return result;
}
