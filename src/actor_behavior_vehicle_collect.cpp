// @flags /O2 /arch:SSE /Gr
// A driver fetching a gunner stops near the chosen ally and offers a seat.

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_vehicle_slots.h"
#include "ai_actor.h"
#include "actor_behavior.h"
#include "actor_behavior_vehicle_collect.h"
#include "actor_behavior_vehicle_crew.h"
#include "actor_movement_goals.h"

#define k_pickup_clearance_radii 2.0f

// Ends the pickup if the ally is missing or a gunner is no longer needed. Once the approach starts,
// missing vehicle settings also end it. At less than twice the configured radius, the driver stops
// and requests vehicle entry without specifying a seat.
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
		s_tag_element *settings = actor_get_character_vehicle_entry(actor_index,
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
