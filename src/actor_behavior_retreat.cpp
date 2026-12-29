// @flags /O2 /arch:SSE /Gr
/* In retreat (_behavior_retreat), the actor seeks firing positions away from its threat until it reaches safety
   or the search fails. Start at g_actor_behavior_retreat for the callbacks. The movement step in
   actor_retreat_movement.cpp calls the position tests and search below. The tick below counts the retreat's
   timers and requests the lines that the actor speaks. The start is in actor_behavior_retreat_start.cpp and
   the control update in actor_behavior.cpp. */

#include "base_definitions.h"
#include "unit_record.h"
#include "unit_dialogue_state.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "actor_path_movement.h"
#include "actor_firing_position_request.h"
#include "props.h"

#include "actor_behavior_retreat.h"
#include "path_node_bindings.h"
#include "actor_behavior_retreat_start.h"
#include "actor_behavior_vehicle_melee.h"
#include "actor_retreat_movement.h"
#include "actor_behavior.h"
#include "ai_path_locations.h"
#include "unit_animation_control.h"
#include "structure_point_cluster.h"
#include "actor_unit_management.h"
#include "object_queries.h"
#include "ai_visibility_probes.h"
#include "ai.h"

enum
{
	k_retreat_fallback_line = 0xc
};

#define k_retreat_repeller_weight 10.0f
#define k_retreat_repeller_radius 3.0f
#define k_minimum_retreat_travel 4.0f
#define k_minimum_threat_distance 4.0f
#define k_preferred_threat_distance 7.0f
#define k_minimum_retreat_line_delay 0.5f
#define k_maximum_retreat_line_delay 1.5f

void __stdcall actor_behavior_retreat_tick(long actor_index, s_slot *slot);

// Ends the retreat when no position was found or the actor is safe, and bars it from starting again in the
// same decision step.
// @retail 0x1b0270
short __stdcall actor_behavior_retreat_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_retreat_slot_state *state = (s_retreat_slot_state *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->route.has_given_up || state->route.has_reached_safety)
	{
		g_actor_behavior_handler_table[_behavior_retreat]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Forgets the retreat destination when firing positions are released.
// A release of dynamic positions leaves a scenario destination intact.
// @retail 0x1b06f0
void __stdcall actor_behavior_retreat_forget(long actor_index, s_slot *slot, bool dynamic_only)
{
	s_retreat_slot_state *state = (s_retreat_slot_state *)slot;

	if (!dynamic_only || (state->route.destination_reference.block_or_type & k_dynamic_firing_position_flag))
		state->route.destination_reference = g_firing_position_none;
}

// All alert states qualify on foot or at the wheel. Passengers cannot retreat.
long g_actor_behavior_retreat_mask = k_any_alert_on_foot_or_driver_mask;

s_slot_action_handler g_actor_behavior_retreat =
{
	{
		_behavior_retreat, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_retreat_priority, actor_behavior_retreat_evaluate, actor_behavior_retreat_start, slot_proc_nothing,
		_behavior_retreat_group, {0},
		actor_behavior_release_reference, 0, 0, 0, actor_behavior_retreat_forget, 0, 0
	},
	// Retreat returns its decision as a long, zero or one.
	(t_slot_start)actor_behavior_retreat_move, actor_behavior_retreat_tick, actor_behavior_retreat_update_controls
};
static c_slot_mask_initializer actor_retreat_initialize_mask(g_actor_behavior_retreat.head.mask, g_actor_behavior_retreat_mask);

// Returns true if the actor finishes its route to a claimed position that still exists.
// The actor also counts as having arrived inside its arrival radius unless it can see
// all or part of the threat.
// @retail 0x1b02a0
bool actor_has_reached_retreat_position(long actor_index)
{
	bool result = false;
	s_record_pool *actors = g_actors;
	s_actor_view *actor = (s_actor_view *)(actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));

	if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
	{
		s_firing_position_definition_view *target = firing_position_resolve_reference(actor->claimed_firing_position);

		if (target)
		{
			// Arrival at a different goal does not count. The route status uses a second lookup
			// in the actor pool to match the original's code.
			if (((s_actor_view *)actors->data)[actor_index & k_record_pool_index_mask].route_status == k_route_arrived &&
				(actor->goal_type == _goal_firing_position || actor->goal_type == _goal_perch ||
					actor->goal_type == _goal_direct_firing_position) &&
				REFERENCE_EQUAL(actor->goal_target, actor->claimed_firing_position))
			{
				result = true;
				goto done;
			}

			real radius = actor_get_arrival_radius(actor_index);
			point3f point;
			vector3f offset;

			path_point_get_world_position(&target->point, &point);
			vector3d_from_points3d(&actor->position, &point, &offset);
			if (offset.j * offset.j + offset.i * offset.i + offset.k * offset.k < radius * radius)
			{
				if (actor->threat_prop_ref_index == NONE)
				{
					result = true;
					goto done;
				}
				bool threat_visible = false;
				s_prop_view_fields *view = prop_view_fields_get(actor->threat_prop_ref_index);

				if (view)
					threat_visible = view->visibility == _sight_clear || view->visibility == _sight_partial;
				result = !threat_visible;
			}
		}
	}
done:
	return result;
}

// Find and claim a position away from the current threat or the last actor remembered as a threat.
// During a forced retreat the search can consider positions that break a rule after trying
// the others. It can also fall back to a random choice.
// @retail 0x1b0540
void actor_find_retreat_position(long actor_index, s_actor_retreat_route *route)
{
	s_firing_position_request request;
	memset(&request, 0, sizeof(request));
	s_actor_view *actor = actor_get(actor_index);
	request.repeller_weight = k_retreat_repeller_weight;
	request.repeller_radius = k_retreat_repeller_radius;
	request.type = _firing_position_search_retreat;
	request.uses_target_repeller = true;
	request.minimum_travel_distance = k_minimum_retreat_travel;
	request.minimum_target_distance = k_minimum_threat_distance;
	request.preferred_target_distance = k_preferred_threat_distance;

	if (actor->threat_prop_ref_index != NONE)
	{
		// The search reads threat_prop_ref_index itself unless we supply an explicit point.
		// The start of the retreat clears unused_search_flag and no code sets it, so the copy is always false.
		request.unused_search_flag = route->unused_search_flag;
	}
	else if (route->threat_actor_index != NONE)
	{
		actor_update_path_location(route->threat_actor_index);
		s_actor_view *threat = actor_get(route->threat_actor_index);
		// The full object record supplies the cluster containing the unit.
		s_object_common_datum *unit = (s_object_common_datum *)object_get(threat->unit_index);
		request.has_explicit_point = true;
		request.explicit_point = threat->position;
		request.explicit_location.sector_index = threat->path_location.sector_index;
		request.explicit_location.point = threat->path_location.point;
		request.explicit_cluster_index = unit->location.cluster_index;
	}
	if (route->forced_retreat_ticks > 0)
	{
		request.allows_flagged_positions = true;
		request.allows_random_fallback = true;
	}

	// Claim the position now, displacing its previous owner. Failure releases the old claim.
	// The control update sets the movement goal. If the search leaves no reusable path data,
	// a later search can fall back on the claimed position (firing_position_search_with_fallback).
	byte *scratch = ai_scratch_buffer_get();
	s_firing_position_candidate_view candidate;
	long displaced_actor_index;
	bool has_valid_search_path;
	route->destination_reference = actor_find_firing_position(actor_index, &request, &candidate,
		&displaced_actor_index, scratch, &has_valid_search_path);
	route->destination_reference = actor_adopt_firing_position(actor_index, route->destination_reference,
		displaced_actor_index, scratch, has_valid_search_path, false);
	route->can_reuse_position = !REFERENCE_EQUAL(route->destination_reference, g_firing_position_none) && !has_valid_search_path;
	route->needs_new_position = false;
	ai_scratch_buffer_release(scratch);
}

// Advances the retreat timers and periodically requests a retreat line.
// Only ticks in which the unit has no current line (a dialogue priority of zero or less) count toward
// the next one.
// @retail 0x1b0020
void __stdcall actor_behavior_retreat_tick(long actor_index, s_slot *slot)
{
	// Keep the pool reads here so the compiler preserves the order of the timer updates.
	s_actor_view *actor = (s_actor_view *)(g_actors->data +
		(actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	++((s_retreat_slot_state *)slot)->route.elapsed_ticks;
	if (((s_retreat_slot_state *)slot)->route.forced_retreat_ticks > 0)
		--((s_retreat_slot_state *)slot)->route.forced_retreat_ticks;

	long unit_index = actor->unit_index;
	s_unit_record *unit = (s_unit_record *)((s_object_header_view *)g_object_headers->data)
		[unit_index & k_record_pool_index_mask].object;
	// The dialogue state lies at a variable offset inside the unit.
	if (((s_unit_dialogue_state *)((byte *)unit + unit->dialogue_offset))->request.priority <= 0)
	{
		if (((s_retreat_slot_state *)slot)->route.dialogue_delay_ticks > 0)
			--((s_retreat_slot_state *)slot)->route.dialogue_delay_ticks;
		else
		{
			unit_dialogue_submit_fallback_then_entry(k_retreat_fallback_line, NONE, unit_index,
				k_retreat_dialogue_priority, NULL);
			dword *seed = &g_random_seeds->deterministic_seed;
			*seed = k_random_multiplier * *seed + k_random_increment;
			real random_fraction = (real)(*seed >> k_random_result_shift) * k_slot_random_scale;
			((s_retreat_slot_state *)slot)->route.dialogue_delay_ticks = (short)real_to_long(
				(k_minimum_retreat_line_delay + (k_maximum_retreat_line_delay - k_minimum_retreat_line_delay) *
					random_fraction) * g_game_time_globals->ticks_per_second);
		}
	}
}

// Returns true only if the destination gives a clear view of a noticed threat.
// Partial sight can delay arrival, but it does not disqualify a destination here.
// @retail 0x1b0400
bool actor_retreat_position_is_exposed(long actor_index, s_actor_retreat_route *route)
{
	s_actor_view *actor = actor_get(actor_index);
	bool is_exposed = false;
	s_actor_object_observation *observation;
	s_firing_position_definition_view *destination;
	if (actor->threat_prop_ref_index != NONE && !REFERENCE_EQUAL(route->destination_reference, g_firing_position_none))
	{
		destination = firing_position_resolve_reference(route->destination_reference);
		if (destination)
		{
			s_prop_node_view *threat_prop = prop_node_get(actor->threat_prop_ref_index);
			observation = prop_observation_get_from_ref((s_prop_ref *)threat_prop);
			point3f retreat_point;
			point3f aim_origin;
			path_point_get_world_position(&destination->point, &retreat_point);
			// For a position on a moving object, looks up the cluster above its world point and discards the result,
			// as in the original.
			if (destination->binding_index != NONE)
				structure_find_cluster_above_point(g_loaded_level_section, &retreat_point);
			actor_predict_aim_origin(actor->unit_index, _aim_origin_crouching, &retreat_point, NULL, NULL, &aim_origin);
			long ignored_object_index = threat_prop->object_index;
			s_slot_object_view *threat_object = object_get(ignored_object_index);
			if (threat_object->type == _object_kind_biped && threat_object->parent_index != NONE)
				ignored_object_index = threat_object->parent_index;
			ignored_object_index = object_get_controlling_parent(ignored_object_index);
			short sight_rating = ai_rate_line_of_sight(destination->cluster_index, &aim_origin,
				&observation->sight_point, observation->location.cluster_index, ignored_object_index,
				_sight_probe_offset_source, false, actor->vehicle_index != NONE, false, NULL);
			if (threat_prop->state >= _prop_perceived)
				is_exposed = sight_rating == _sight_clear;
		}
	}
	return is_exposed;
}
