// @flags /O2 /arch:SSE /Gr
// The squad area behavior moves an actor between firing positions in the areas assigned to its squad.
// Several behaviors share the callback here that always tells them to continue.

#include "base_definitions.h"
#include "actor_behavior.h"
#include "actor_path_movement.h"
#include "actor_threat_assessment.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "actor_behavior_squad_area.h"
#include "actor_path_planning.h"
#include "squad_management.h"
#include "ai.h"

enum
{
	k_squad_area_types = 5, // Default and preferred areas, bits 0 and 2 in the squad's area filter.
	k_foot_path_exclusion_limit = 4
};

#define k_squad_arrival_distance 0.6f
#define k_pursuit_arrival_distance 1.2f
#define k_squad_vehicle_speed 0.6f

// Gives the squad area behavior minimum priority when the actor's squad has an area it can use.
// @retail 0x1bcc90
short __stdcall actor_behavior_squad_area_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;
	s_squad_area_search iterator;

	squad_begin_area_search(&iterator, (short)actor->squad_index, k_squad_area_types, actor->vehicle_index != NONE);
	if (squad_find_next_area(&iterator) != NONE)
		result = k_actor_priority_minimum;
	return result;
}

// Looks for the next firing position in the squad's areas and tries to move the actor there.
// Returns false only if the search finds no position. The actor remembers positions it reaches or nearly
// reaches so normal scoring skips them. Random fallback clears this history. If movement cannot start,
// it remembers the candidate immediately in a vehicle or once path_exclusion_mask exceeds the limit on foot.
// Failed routes can advance the mask or reset it to zero. The mask selects saved links to avoid
// on a fresh ground route search.
// @retail 0x1bcd00
bool __stdcall actor_behavior_squad_area_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);

	if (actor_get(actor_index)->can_update_path)
	{
		byte *scratch;
		s_firing_position_request request;
		long previous_owner_index;
		bool has_valid_search_path;

		if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) &&
			(actor->route_status == k_route_arrived ||
				(actor->is_pursuing_aggressively ? k_pursuit_arrival_distance : k_squad_arrival_distance) >
					actor_get_remaining_path_length(actor_index)))
		{
			actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
		}

		memset(&request, 0, sizeof(request));
		request.type = _firing_position_search_squad_area;
		request.allows_random_fallback = true;
		request.prefers_forward_positions = true;
		request.restricts_default_areas = actor->threat_level <= _threat_search_complete;
		scratch = ai_scratch_buffer_get();
		s_reference reference = actor_find_firing_position(actor_index, &request, 0, &previous_owner_index, scratch,
			&has_valid_search_path);
		if (REFERENCE_EQUAL(reference, g_firing_position_none))
		{
			actor_get(actor_index)->can_update_path = false;
			result = false;
		}
		else
		{
			s_reference candidate = reference;

			reference = actor_adopt_firing_position(actor_index, reference, previous_owner_index, scratch, has_valid_search_path, true);
			if (REFERENCE_EQUAL(reference, g_firing_position_none) &&
				(actor->path_exclusion_mask > k_foot_path_exclusion_limit || actor->vehicle_index != NONE))
			{
				actor_remember_firing_position(actor_index, candidate, false);
			}
		}
		ai_scratch_buffer_release(scratch);
	}
	return result;
}

// Allows the actor to pass through its goal and play idle animations, and slows it down in a vehicle.
// @retail 0x1bce80
void __stdcall actor_behavior_squad_area_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->can_pass_through = true;
	actor->allows_idle_animation = true;
	actor->allows_moving_idle_animation = true;
	if (actor->vehicle_index != NONE)
		actor->speed_scale = k_squad_vehicle_speed;
}

// @retail 0x1bced0
short __stdcall actor_behavior_evaluate_continue(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	return g_actor_behavior_result_continue;
}

s_slot_action_handler g_actor_behavior_squad_area =
{
	{
		_behavior_squad_area, _slot_action, k_any_alert_on_foot_or_driver_mask, k_initial_decision_stamp, 0,
		actor_behavior_squad_area_priority, actor_behavior_evaluate_continue, slot_start_true, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_squad_area_move, 0, actor_behavior_squad_area_control
};
