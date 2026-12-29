// @flags /O2 /arch:SSE /Gr
// The search for a lost target, the cover group and the triggers that send an actor into cover or into melee.
// For the search, start at actor_behavior_search_area_evaluate. For cover, start at actor_behavior_cover_group_choose.
// A trigger returns the behavior to start, or NONE. The melee and passenger triggers and the search
// aiming controls follow the handler tables.

#include "base_definitions.h"
#include "ai_dialogue_requests.h"
#include "unit_accessors.h"
#include "actor_firing_position_request.h"
#include "firing_position_scoring.h"
#include "firing_position_ownership.h"

#include "actor_behavior.h"
#include "actor_behavior_cover_triggers.h"
#include "actor_shared_records.h"
#include "actor_threat_assessment.h"
#include "ai_team_sides.h"
#include "game_loop.h"
#include "props.h"
#include "layout_checks.h"
#include "object_script_values.h"
#include "path_node_bindings.h"
#include "actor_behavior_take_cover.h"
#include "actor_behavior_command_script.h"
#include "character_tag_accessors.h"
#include "game_difficulty_table.h"
#include "ai.h"
#include "random_fraction.h"
#include "actor_props.h"
#include "actor_behavior_target_search.h"
#include "structure_point_cluster.h"
#include "unit_animation_control.h"

enum
{
	_dialogue_search_area = 0x4c,
	_difficulty_melee_cooldown = 0x15
};

// Each mask combines alert states with the movement modes that allow the trigger.
enum
{
	k_cover_driver_states = 0xbe0,
	k_cover_pressure_states = 0x7e0
};

#define k_search_maximum_distance 20.0f
#define k_outmatched_attention_threshold 0.8f
#define k_rear_threat_distance 20.0f
#define k_rear_threat_forward_dot_limit -0.1f
#define k_passenger_shield_threshold 0.25f

struct s_cover_group_slot
{
	s_slot_header header;
	bool has_entered_cover_group; // Set on entry. No callback reads it.
	bool is_ready_to_regroup;
	byte unknown0e[0x40 - 0xe];
};

CHECK_SIZE(s_cover_group_slot, sizeof(s_slot));
CHECK_OFFSET(s_cover_group_slot, is_ready_to_regroup, 0xd);

void __stdcall actor_behavior_search_area_control(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_melee_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_passenger_trigger(long actor_index, s_slot *slot);

// Start the area search and return true if the actor has a target.
// A prop reference records what this actor knows about one object.
// Record the area already searched. Before choosing a point, one actor can
// announce the search for the group.
// @retail 0x1b6930
bool __stdcall actor_behavior_search_area_start(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		prop_search_record_area(node->prop_index);
		if (view && view->search_mode == _search_last_known_position &&
			clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
			ai_dialogue_request_actor_line(_dialogue_search_area, actor_index, NULL, node->object_index, NONE);
	}
	else
		result = false;
	return result;
}

// Choose the next search point and return true if the actor finds a permanent one.
// Use the last known position and direction to search within 20 units.
// A temporary position (k_dynamic_firing_position_flag) does not count.
// If no point qualifies, end the search. If the tracking record is missing,
// return false without ending the search.
// @retail 0x1b69e0
bool __stdcall actor_search_choose_next_point(long actor_index, long prop_ref_index)
{
	s_firing_position_request request;
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(prop_ref_index);
	// prop_node_view returns the first part of the tracking record. Use the full record for
	// search_direction. Reusing the node avoids a second lookup.
	s_prop_tracking_view *view = (s_prop_tracking_view *)prop_node_view(node);
	if (view)
	{
		// The scorer flags visited areas and points in clear view less than six units along the approach.
		memset(&request, 0, sizeof(request));
		request.type = _firing_position_search_target_or_leader;
		request.search_prop_ref_index = actor->current_target_prop_ref_index;
		request.checks_visited_areas = true;
		request.last_detection_time = view->last_detection_time;
		request.allows_visible_points = false;

		vector3f *direction = &view->search_direction;
		if (direction->i * direction->i + direction->j * direction->j + direction->k * direction->k > 0.0f)
		{
			request.has_preferred_direction = true;
			request.preferred_direction = *direction;
			request.needs_target_path_direction = true;
			request.needs_direct_target_direction = true;

			// Continue from the last investigation point, even if its object has moved.
			if (view->search_mode == _search_investigation_point)
			{
				s_path_node_position *point = &view->investigation_destination;
				path_point_get_world_position(point, &request.explicit_point);
				short cluster_index = view->investigation_destination.binding_index == NONE ?
					view->investigation_cluster_index : structure_find_cluster_above_point(g_loaded_level_section, &request.explicit_point);
				request.has_explicit_point = true;
				request.explicit_location.point = *point;
				request.explicit_location.sector_index = view->investigation_sector_index;
				request.explicit_cluster_index = cluster_index;
			}
		}

		// Only points within this travel distance of the actor qualify.
		s_firing_position_candidate_view entry;
		request.maximum_distance = k_search_maximum_distance;
		bool has_reusable_path_data;
		byte *scratch = ai_scratch_buffer_get();
		/* The owner index that the call reports is written into reference itself, and the result then
		   overwrites it. The original does the same. */
		s_reference reference = actor_find_firing_position(actor_index, &request,
			&entry, (long *)&reference, scratch, &has_reusable_path_data);
		if (!REFERENCE_EQUAL(reference, g_firing_position_none) && !(reference.block_or_type & k_dynamic_firing_position_flag))
		{
			// A dynamic position has no scenario area to remember, so the test above excludes it.
			// A permanent path point starts a definition that also names its cluster and sector.
			s_firing_position_source_record const *definition = (s_firing_position_source_record const *)entry.path_position;
			view->search_mode = _search_investigation_point;
			view->investigation_destination = *entry.path_position;
			view->investigation_cluster_index = definition->cluster_index;
			view->investigation_sector_index = definition->sector_index;
			short area_index = NONE;
			s_firing_position_definition_view *position_definition = firing_position_resolve_reference(reference);

			if (position_definition)
				area_index = position_definition->area_index;
			prop_search_set_new_area(node->prop_index, reference.block_or_type, area_index);
			result = true;
		}
		else
		{
			prop_search_finish(prop_ref_index, _search_exhausted, actor_index);
			view->has_search_failed = true;
			result = false;
		}
		ai_scratch_buffer_release(scratch);
	}
	return result;
}

// Returns continue until the actor can update its path, then searches once for a point and returns NONE.
// The point goes into the tracking record. This behavior does not move the actor.
// The search group can then choose inspect or track_target to move the actor.
// It waits only while the actor remembers the target or is regaining contact.
// A missing target or tracking record ends the behavior immediately.
// @retail 0x1b6c90
short __stdcall actor_behavior_search_area_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

		if (node->state >= _prop_remembered && prop_node_view(node))
		{
			if (!actor->can_update_path)
				result = g_actor_behavior_result_continue;
			else
			{
				actor_search_choose_next_point(actor_index, actor->current_target_prop_ref_index);
				actor_get(actor_index)->can_update_path = false;
			}
		}
	}
	return result;
}

// Return zero ticks of cover for an actor ready to regroup.
// Keep the local in the inline helper for the original compiler.
PRIVATE __forceinline long actor_cover_finished_ticks(void)
{
	long remaining_ticks = 0;
	return remaining_ticks;
}

// Returns the number of ticks left in cover, or zero when the actor is ready to regroup.
// Looks for the take-cover timer first and the peek timer only if take cover is absent.
// Returns k_cover_no_timer if the cover group is absent or the chosen timer is missing or uninitialized.
// The timer is read as stored, even when cover is indefinite or the countdown has passed zero.
// @retail 0x1b6e50
short actor_cover_get_remaining_ticks(long actor_index)
{
	short result = k_cover_no_timer;
	short level = actor_behavior_find_level(actor_index, _behavior_cover_group);

	if (level != NONE)
	{
		s_actor_view *actor = actor_get(actor_index);

		if (((s_cover_group_slot *)&actor->slots[level])->is_ready_to_regroup)
		{
			result = (short)actor_cover_finished_ticks();
			goto done;
		}
		level = actor_behavior_find_level(actor_index, _behavior_take_cover);
		if (level == NONE)
			level = actor_behavior_find_level(actor_index, _behavior_peek);
		if (level != NONE)
		{
			s_actor_cover_state const *timer = &((s_cover_slot const *)&actor->slots[level])->cover;

			if (timer->is_initialized)
				result = timer->remaining_ticks;
		}
	}
done:
	return result;
}

// Select cover against a stronger target that pays enough attention to the actor.
// Aggressive pursuit prevents this choice. A recent hit gives the target full
// attention even when it faces away.
// @retail 0x1b6ef0
short __stdcall actor_behavior_cover_outmatched_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE && !actor->is_pursuing_aggressively)
	{
		s_prop_view_fields *view = prop_view_fields_get(actor->current_target_prop_ref_index);

		if (view && view->enemy_attention >= k_outmatched_attention_threshold)
		{
			s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

			if (character && character->enemy_strength_advantage > g_math_real_zero &&
				view->strength_advantage >= character->enemy_strength_advantage)
				result = _behavior_cover_group;
		}
	}
	return result;
}

// Selects cover when the target is marked unreachable and pressure reaches the character's limit.
// Pressure is the actor's smoothed threat level.
// @retail 0x1b6f80
short __stdcall actor_behavior_cover_unreachable_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

		if (character && prop_is_marked_unreachable(actor->current_target_prop_ref_index) &&
			actor->smoothed_threat >= character->unreachable_pressure_limit)
			result = _behavior_cover_group;
	}
	return result;
}

// Selects cover for a target inside the character's proximity distance if the actor still perceives it
// or has just lost it. Close approach and aggressive pursuit both suppress this trigger.
// @retail 0x1b70f0
short __stdcall actor_behavior_cover_proximity_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE && !actor->is_close_approach_enabled && !actor->is_pursuing_aggressively)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

			if (node->state >= _prop_perceived && node->state <= _prop_just_lost && character->proximity_distance > node->distance)
				result = _behavior_cover_group;
		}
	}
	return result;
}

// Selects cover when recent body damage to the vehicle exceeds its configured threshold.
// @retail 0x1b7190
short __stdcall actor_behavior_cover_vehicle_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *vehicle = object_get(actor->vehicle_index);
	short result = g_actor_behavior_result_none;
	s_character_vehicle_entry *vehicle_settings = (s_character_vehicle_entry *)actor_get_character_vehicle_entry(actor_index, vehicle->tag_index);

	if (vehicle_settings && vehicle_settings->cover_damage_threshold > 0.0f &&
		vehicle->lingering_body_damage > vehicle_settings->cover_damage_threshold)
		result = _behavior_cover_group;
	return result;
}

// Tests the permission bit for this behavior in the current decision.
PRIVATE __forceinline byte actor_cover_is_enabled(long behavior_type)
{
	return (g_actor_behavior_allowed_types[behavior_type >> k_behavior_type_word_shift] >> (behavior_type & k_behavior_type_bit_mask)) & 1;
}

// Selects cover by chance when pressure (smoothed threat) reaches the minimum and health
// and shields are at or below their limits. The actor must be past the cooldown.
// Aggressive pursuit or a visible target too close to the actor rules out the roll.
// The chance per tick depends on where pressure falls between the two configured thresholds.
// A successful roll starts the cooldown immediately. This trigger requires character cover settings.
// @retail 0x1b7210
short __stdcall actor_behavior_cover_pressure_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE && !actor->is_pursuing_aggressively)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);
		s_game_time_globals *time_globals = g_game_time_globals;

		if ((actor->times[k_cover_pressure_timer] == NONE ||
			(real)(time_globals->game_time - actor->times[k_cover_pressure_timer]) *
				time_globals->seconds_per_tick > character->cooldown_time) &&
			actor->smoothed_threat >= character->minimum_pressure &&
			character->health_limit >= actor->body_vitality &&
			character->shield_limit >= actor->shield_vitality)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

			if (!(character->minimum_visible_distance > node->distance) || node->visual_detection_level < _detection_faint)
			{
				s_slot_handler *cover_handler = g_actor_behavior_handler_table[_behavior_cover_group];
				if (cover_handler->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
					(cover_handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
					actor_cover_is_enabled(_behavior_cover_group) != 0)
				{
					// Interpolate the one-second probability before converting it to a chance per tick.
					real pressure_fraction;

					if (actor->smoothed_threat > character->upper_pressure_limit)
					{
						pressure_fraction = 1.0f;
					}
					else
					{
						real range = character->upper_pressure_limit - character->minimum_pressure;

						pressure_fraction = 0.0f;
						if (!(0.0f >= range))
							pressure_fraction = (actor->smoothed_threat - character->minimum_pressure) / range;
					}
					if (ai_probability_per_tick(character->low_pressure_chance +
						(character->high_pressure_chance - character->low_pressure_chance) * pressure_fraction) >
						random_draw_fraction(&g_random_seeds->deterministic_seed))
					{
						actor->times[k_cover_pressure_timer] = time_globals->game_time;
						result = _behavior_cover_group;
					}
				}
			}
		}
	}
	return result;
}

// Measures how closely the direction to the threat lines up with the actor's facing.
PRIVATE __forceinline real actor_cover_direction_dot_product(vector3f const *first_direction, vector3f const *second_direction)
{
	// The volatile read preserves the order of the products to match the original's code.
	return *(real const volatile *)&first_direction->i * second_direction->i +
		first_direction->j * second_direction->j + first_direction->k * second_direction->k;
}

// Reports whether the current animation blocks a new action.
PRIVATE __forceinline bool actor_cover_unit_is_busy(long unit_index)
{
	bool is_busy = false;
	is_busy = unit_animation_blocks_new_action(unit_index);
	return is_busy;
}

// Selects cover when a serious threat is behind the actor within twenty units and the unit is free to act.
// @retail 0x1b74c0
short __stdcall actor_behavior_cover_rear_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE && !actor_cover_unit_is_busy(actor->unit_index))
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && node->distance < k_rear_threat_distance && view->threat_level >= _threat_off_axis_fire &&
			actor_cover_direction_dot_product(&view->direction_to_object, &actor->forward) < k_rear_threat_forward_dot_limit)
		{
			result = _behavior_cover_group;
		}
	}
	return result;
}

// Returns zero priority for behaviors that need a separate trigger to start.
// @retail 0x1b75a0
short __stdcall actor_behavior_priority_zero(long actor_index)
{
	return k_actor_priority_none;
}

// Return continue while the actor has an enemy target and is not yet ready to regroup.
// Losing the target or pursuing aggressively ends cover. Once ready to regroup,
// the actor can have any target. Return the regroup behavior if allowed.
// Return NONE in all other cases to end cover.
// The actor still has to join or form a group before regroup can start.
// @retail 0x1b75b0
short __stdcall actor_behavior_cover_group_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE && !actor->is_pursuing_aggressively)
	{
		s_cover_group_slot *state = (s_cover_group_slot *)slot;

		if (state->is_ready_to_regroup)
		{
			s_slot_handler *handler = g_actor_behavior_handler_table[_behavior_cover_regroup];

			if (handler->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
				(handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
				actor_cover_is_enabled(_behavior_cover_regroup) != 0)
			{
				result = _behavior_cover_regroup;
			}
		}
		else if (prop_node_get(actor->current_target_prop_ref_index)->type == _prop_enemy)
		{
			result = g_actor_behavior_result_continue;
		}
	}
	return result;
}

// Enter the cover group and return true on success. Aggressive pursuit prevents entry.
// On entry, leave search mode and clear the four remembered positions.
// @retail 0x1b7650
bool __stdcall actor_behavior_cover_group_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->is_pursuing_aggressively)
	{
		s_cover_group_slot *state = (s_cover_group_slot *)slot;

		actor->is_searching = false;
		actor->activity_mode = _activity_alert;
		state->has_entered_cover_group = true;

		// Keep a second actor lookup for the original compiler.
		s_actor_view *history_owner = actor_get(actor_index);
		short i;

		history_owner->position_history_index = k_firing_position_history_count - 1;
		for (i = 0; i < k_firing_position_history_count; i++)
			history_owner->firing_position_history[i].reference = g_firing_position_none;
		result = true;
	}
	return result;
}

// Choose a child behavior by priority. Aggressive pursuit returns NONE immediately.
// If the priority check chooses no child, mark the actor ready to regroup
// and return the rest behavior.
// @retail 0x1b76d0
short __stdcall actor_behavior_cover_group_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->is_pursuing_aggressively)
		return g_actor_behavior_result_none;

	short result = actor_behavior_choose_prioritized(actor_index, level, candidate_slot);

	if (result == g_actor_behavior_result_none)
	{
		((s_cover_group_slot *)&actor->slots[level])->is_ready_to_regroup = true;
		result = _behavior_at_rest;
	}
	return result;
}

// Alert states 2 to 9, on foot or driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_search_area_mask = k_target_search_states;

s_slot_action_handler g_actor_behavior_search_area =
{
	{
		_behavior_search_area, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_target_priority, actor_behavior_search_area_evaluate,
		actor_behavior_search_area_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_search_area_control
};
static c_slot_mask_initializer actor_search_area_initialize_mask(g_actor_behavior_search_area.head.mask, g_actor_behavior_search_area_mask);

s_slot_trigger_handler g_actor_behavior_cover_outmatched =
{
	_behavior_cover_outmatched, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0, actor_behavior_cover_outmatched_trigger
};

// As a mask, NONE sets every bit. This trigger is allowed in every alert state, on foot or in any seat.
s_slot_trigger_handler g_actor_behavior_cover_unreachable =
{
	_behavior_cover_unreachable, _slot_trigger, NONE, k_initial_decision_stamp, 0, actor_behavior_cover_unreachable_trigger
};

// Alert states 7 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_cover_melee_trigger_mask = k_combat_on_foot_mask;

s_slot_trigger_handler g_actor_behavior_cover_melee =
{
	_behavior_cover_melee, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_cover_melee_trigger
};
static c_slot_mask_initializer actor_cover_melee_initialize_mask(g_actor_behavior_cover_melee.mask, g_actor_behavior_cover_melee_trigger_mask);

s_slot_trigger_handler g_actor_behavior_cover_proximity =
{
	_behavior_cover_proximity, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0, actor_behavior_cover_proximity_trigger
};

// Alert states 5 to 9, driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_cover_vehicle_trigger_mask = k_cover_driver_states;

s_slot_trigger_handler g_actor_behavior_cover_vehicle =
{
	_behavior_cover_vehicle, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_cover_vehicle_trigger
};
static c_slot_mask_initializer actor_cover_vehicle_initialize_mask(g_actor_behavior_cover_vehicle.mask, g_actor_behavior_cover_vehicle_trigger_mask);

// Alert states 5 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_cover_pressure_trigger_mask = k_cover_pressure_states;

s_slot_trigger_handler g_actor_behavior_cover_pressure =
{
	_behavior_cover_pressure, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_cover_pressure_trigger
};
static c_slot_mask_initializer actor_cover_pressure_initialize_mask(g_actor_behavior_cover_pressure.mask, g_actor_behavior_cover_pressure_trigger_mask);

s_slot_trigger_handler g_actor_behavior_cover_passenger =
{
	_behavior_cover_passenger, _slot_trigger, k_any_alert_driver_mask, k_initial_decision_stamp, 0, actor_behavior_cover_passenger_trigger
};

// Alert states 5 to 9, driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_cover_rear_trigger_mask = k_cover_driver_states;

s_slot_trigger_handler g_actor_behavior_cover_rear =
{
	_behavior_cover_rear, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_cover_rear_trigger
};
static c_slot_mask_initializer actor_cover_rear_initialize_mask(g_actor_behavior_cover_rear.mask, g_actor_behavior_cover_rear_trigger_mask);

s_slot_child g_actor_behavior_cover_group_child_table[] =
{
	{_behavior_boarding_vehicle, k_child_can_interrupt_flag, _vehicle_board_timer, {0}, k_board_retry_seconds, 0, 0},
	{_behavior_cover_melee, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_vehicle_grenade, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_crouch_trigger, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_driver_evasion, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_evade_trigger, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_vehicle_reposition, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_take_cover, 0, NONE, {0}, 0.0f, 0, 0},
};

// Alert states 2 to 9, on foot or in any seat. The handler gets this mask at startup, as in the original.
long g_actor_behavior_cover_group_mask = k_alert_states_2_to_9;

s_slot_group_handler g_actor_behavior_cover_group =
{
	{
		_behavior_cover_group, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_priority_zero, actor_behavior_cover_group_evaluate,
		actor_behavior_cover_group_start, 0, _behavior_top, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_cover_group_choose, (long)NUMBEROF(g_actor_behavior_cover_group_child_table),
	g_actor_behavior_cover_group_child_table
};
static c_slot_mask_initializer actor_cover_group_initialize_mask(g_actor_behavior_cover_group.head.mask, g_actor_behavior_cover_group_mask);

// Choose melee for a clearly detected target in range and outside a vehicle. The first attack
// needs no cooldown. Later attacks must wait longer than the delay scaled by difficulty.
// @retail 0x1b7000
short __stdcall actor_behavior_cover_melee_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);
		s_character_melee_settings *timing = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
		real delay = 0.0f;

		if (timing)
		{
			delay = game_lookup_difficulty_modifier(
				g_current_game->game_mode == _game_mode_campaign_level ? g_current_game->difficulty : _game_difficulty_normal,
				_difficulty_melee_cooldown) * timing->cooldown_time;
		}

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

			if (node->visual_detection_level >= _detection_clear && character->melee_range > node->distance &&
				prop_node_observation(node)->vehicle_index == NONE)
			{
				long last_melee_time = actor->times[k_melee_timer];

				if (last_melee_time == NONE ||
					(g_game_time_globals->game_time - last_melee_time) * g_game_time_globals->seconds_per_tick > delay)
				{
					result = _behavior_melee;
				}
			}
		}
	}
	return result;
}

// Selects cover when a player aboard has less than a quarter shield left and the driver's team
// is not hostile to the player team.
// @retail 0x1b73b0
short __stdcall actor_behavior_cover_passenger_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (!team_is_enemy(actor->team, k_ai_player_team))
	{
		s_object_child_iterator iterator;

		unit_rider_iterator_begin(&iterator, actor->vehicle_index);
		while (unit_rider_iterator_next(&iterator))
		{
			s_slot_object_view *object = object_get(iterator.child_index);

			if (object->player_index != NONE && object->shield_vitality < k_passenger_shield_threshold)
			{
				result = _behavior_cover_group;
				break;
			}
		}
	}

	return result;
}

// Aims at the search point, or at the target's last known place while no point is chosen. Without a target
// the actor keeps its heading.
// @retail 0x1b6d40
void __stdcall actor_behavior_search_area_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->current_target_prop_ref_index));

		if (view)
		{
			if (view->search_mode == _search_last_known_position)
			{
				actor->aiming_mode = _actor_aim_while_moving;
				actor->aiming_direction_type = _actor_direction_target;
			}
			else
			{
				point3f point;

				path_point_get_world_position(&view->investigation_destination, &point);
				actor->aiming_mode = _actor_aim_while_moving;
				actor->aiming_direction_type = _actor_direction_point;
				actor->aiming_target.point = point;
			}
		}
	}
	else
	{
		actor->aiming_mode = _actor_aim_requested;
		actor->aiming_direction_type = _actor_direction_vector;
		actor->aiming_target.vector = actor->forward;
	}
}
