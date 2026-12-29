// @flags /O2 /arch:SSE /Gr
/* On patrol (_behavior_patrol_route), an actor moves between squad areas on foot or in a vehicle.
   Each circuit covers up to 32 areas. Start at actor_patrol_select_destination for the choice
   of area and actor_behavior_patrol_move for the trip there. */

#include "base_definitions.h"
#include "actor_behavior.h"
#include "actor_threat_assessment.h"
#include "actor_path_movement.h"
#include "scenario_squads.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "normalize3d.h"
#include "actor_behavior_patrol.h"
#include "path_node_bindings.h"
#include "squad_management.h"
#include "actor_path_planning.h"
#include "ai.h"

enum
{
	k_patrol_area_type_mask = k_area_type_default_flag | k_area_type_preferred_flag,
	k_minimum_patrol_areas = 2,
	k_patrol_history_bits = 32,
	k_foot_patrol_exclusion_mask_limit = 4,
	k_vehicle_patrol_exclusion_mask_limit = 2
};

#define k_patrol_vehicle_speed_scale 0.6f
#define k_patrol_arrival_distance 0.6f
#define k_patrol_search_distance 50.0f
#define k_patrol_distance_penalty 0.1
#define k_initial_patrol_score -k_real_max

bool __stdcall actor_behavior_patrol_move(long actor_index, s_slot *slot);

// Returns priority one if the squad has at least two areas for the actor to visit.
// @retail 0x1b2ff0
short __stdcall actor_behavior_patrol_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;
	short count = 0;
	s_squad_area_search iterator;

	squad_begin_area_search(&iterator, (short)actor->squad_index, k_patrol_area_type_mask, actor->vehicle_index != NONE);
	while (squad_find_next_area(&iterator) != NONE)
	{
		if (++count >= k_minimum_patrol_areas)
		{
			result = k_actor_priority_minimum;
			break;
		}
	}
	return result;
}

/* Each bit in tried marks one of the first 32 areas returned by the search. The actor marks an area
   when it chooses it, before it arrives. */
struct s_patrol_area_choice
{
	dword tried;
	short zone_index;
	short area_index;
};

struct s_patrol_slot
{
	s_slot_header header;
	s_patrol_area_choice choice;
	byte unknown14[sizeof(s_slot) - sizeof(s_slot_header) - sizeof(s_patrol_area_choice)];
};
CHECK_SIZE(s_patrol_slot, sizeof(s_slot));

bool __stdcall actor_patrol_select_destination(long actor_index, s_patrol_area_choice *choice);

// Clears the record of areas already chosen and returns true if the actor chooses a first destination.
// @retail 0x1b3360
bool __stdcall actor_behavior_patrol_start(long actor_index, s_slot *slot)
{
	s_patrol_area_choice *choice = &((s_patrol_slot *)slot)->choice;

	choice->tried = 0;
	return actor_patrol_select_destination(actor_index, choice);
}

// Allows the actor to pass through destinations and play idle animations. Vehicles use 60 percent speed.
// @retail 0x1b3540
void __stdcall actor_behavior_patrol_set_pace(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->can_pass_through = true;
	actor->allows_idle_animation = true;
	if (actor->vehicle_index != NONE)
		actor->speed_scale = k_patrol_vehicle_speed_scale;
}

s_slot_action_handler g_actor_behavior_patrol =
{
	{
		_behavior_patrol_route, _slot_action, k_any_alert_on_foot_or_driver_mask, k_initial_decision_stamp, 0,
		actor_behavior_patrol_priority, actor_behavior_evaluate_continue, actor_behavior_patrol_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_patrol_move, 0, actor_behavior_patrol_set_pace
};

/* Returns a score that favors nearby areas ahead of the actor. It takes the cosine of the angle
   between the direction to the area and the actor's facing and subtracts a tenth of the distance.
   The caller passes the distance separately because normalize3d also makes the direction a unit
   vector and must run first. */
static __forceinline real actor_patrol_score_area(real distance, vector3f const *direction, vector3f const *facing)
{
	return (real)(dot3f(direction, facing) - distance * k_patrol_distance_penalty);
}

// Chooses the highest-scoring untried area and returns true if the patrol can proceed.
// The search must return at least two areas. Once all have been tried, keep only the last
// choice, clear the firing position history and pick again.
// @retail 0x1b3070
bool __stdcall actor_patrol_select_destination(long actor_index, s_patrol_area_choice *choice)
{
	s_actor_view *actor = actor_get(actor_index);
	short area_ordinal;
	real best_score;
	short best_ordinal;
	short best_zone_index;
	short best_area_index;
	short previous_ordinal;
	previous_ordinal = NONE;
	area_ordinal = 0;
	best_area_index = NONE;
	best_zone_index = NONE;
	best_ordinal = NONE;
	best_score = k_initial_patrol_score;
	s_squad_area_search iterator;
	squad_begin_area_search(&iterator, (short)actor->squad_index, k_patrol_area_type_mask, actor->vehicle_index != NONE);
	// History bits follow iteration order. A zone can reuse another zone's area numbers.
	short area_index = squad_find_next_area(&iterator);
	if (area_index == NONE)
		return false;
	do
	{
		if (area_ordinal >= k_patrol_history_bits)
			break;
		if (!(choice->tried & (1 << area_ordinal)))
		{
			word zone_index = iterator.unsigned_zone_index;
			s_scenario_firing_zone *zones = g_scenario->candidate_zones;
			s_firing_area *areas = zones[zone_index].areas;
			// A center bound to an object node moves with that object.
			// Score the area's center in world space. target is &areas[area_index].center.
			// Byte addressing preserves the stack layout of the scoring loop.
			s_path_node_position *target = (s_path_node_position *)((byte *)areas +
				area_index * (long)sizeof(s_firing_area) + (long)offsetof(s_firing_area, center));
			point3f point;
			vector3f direction;
			if (target->binding_index == NONE)
				vector3d_from_points3d(&actor->position, &target->point, &direction);
			else
			{
				if (!path_node_point_to_world(target->binding_index, &target->point, &point))
					point = target->point;
				vector3d_from_points3d(&actor->position, &point, &direction);
			}
			real score = actor_patrol_score_area(normalize3d(&direction), &direction, &actor->forward);
			if (score > best_score)
			{
				best_ordinal = area_ordinal;
				best_area_index = iterator.current;
				best_zone_index = iterator.zone_index;
				best_score = score;
			}
		}
		else if (area_index == choice->area_index && iterator.zone_index == choice->zone_index)
			previous_ordinal = area_ordinal;
		area_ordinal++;
		area_index = squad_find_next_area(&iterator);
	}
	while (area_index != NONE);
	if (area_ordinal < k_minimum_patrol_areas)
		return false;
	if (best_ordinal != NONE)
	{
		choice->zone_index = best_zone_index;
		choice->area_index = best_area_index;
		choice->tried |= 1 << best_ordinal;
		return true;
	}
	// Carry the last choice into the new circuit so it cannot be chosen twice in a row.
	choice->tried = 1 << previous_ordinal;
	actor = actor_get(actor_index);
	actor->position_history_index = k_firing_position_history_count - 1;
	long history_index = 0;
	do
	{
		actor->firing_position_history[history_index].reference = g_firing_position_none;
		history_index++;
	}
	while (history_index < k_firing_position_history_count);
	// The retry chooses the first destination of the new circuit. Its return value is ignored.
	actor_patrol_select_destination(actor_index, choice);
	return true;
}

// Updates the patrol destination and returns true unless the actor fails to choose an area
// or find a firing position in it. The actor advances to the next area when it reaches
// or nears its claimed position, or has no route left to follow to it.
// Returns true even if adopting the selected position fails.
// @retail 0x1b3380
bool __stdcall actor_behavior_patrol_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	if (actor_get(actor_index)->can_update_path)
	{
		if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) &&
			(actor->route_status == k_route_arrived || actor_get_remaining_path_length(actor_index) < k_patrol_arrival_distance))
		{
			actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
			result = actor_patrol_select_destination(actor_index, &((s_patrol_slot *)slot)->choice);
			if (!result)
				goto done;
		}
		// Find a firing position in the chosen area. Reuse the search path for the move
		// if one is available. A random fallback leaves no reusable path.
		byte *scratch = ai_scratch_buffer_get();
		s_firing_position_request request;
		memset(&request, 0, sizeof(request));
		request.type = _firing_position_search_squad_area;
		request.prefers_forward_positions = true;
		request.restricts_to_area = true;
		request.required_zone_index = ((s_patrol_slot *)slot)->choice.zone_index;
		request.required_area_index = ((s_patrol_slot *)slot)->choice.area_index;
		request.maximum_distance = k_patrol_search_distance;
		request.allows_random_fallback = true;
		request.allows_perches = true;
		request.restricts_default_areas = actor->threat_level <= _threat_search_complete;
		long displaced_actor_index;
		bool has_search_path;
		s_reference reference = actor_find_firing_position(actor_index, &request, 0, &displaced_actor_index, scratch, &has_search_path);
		if (REFERENCE_EQUAL(reference, g_firing_position_none))
		{
			actor_get(actor_index)->can_update_path = false;
			result = false;
		}
		else
		{
			s_reference selected = reference;
			reference = actor_adopt_firing_position(actor_index, selected, displaced_actor_index, scratch, has_search_path, true);
			if (REFERENCE_EQUAL(reference, g_firing_position_none))
			{
				// Failed routes advance path_exclusion_mask. Past the limit, which is lower in a vehicle,
				// remember the position. Normal scoring skips remembered positions.
				// A random fallback clears the history before testing its candidate.
				if (actor->path_exclusion_mask > k_foot_patrol_exclusion_mask_limit ||
					(actor->vehicle_index != NONE && actor->path_exclusion_mask > k_vehicle_patrol_exclusion_mask_limit))
					actor_remember_firing_position(actor_index, selected, false);
			}
		}
		ai_scratch_buffer_release(scratch);
	}
done:
	return result;
}
