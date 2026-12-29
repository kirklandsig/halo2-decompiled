// @flags /O2 /Ob1 /arch:SSE /Gr
// The combat group (_behavior_combat) chooses how to fight. Each choice is a child behavior.
// Its ranged attack child (_behavior_ranged_attack) manages aim, fire, cover and callouts here. The movement callback
// of this child, actor_behavior_ranged_attack_move, is in actor_firing_position_update.cpp. It chooses the firing
// position and sets flags in the slot that the callbacks here read.
// Two functions serve other files. actor_lookup_engagement_limits gives the search for a firing position the range
// of the weapon, and actor_rate_line_of_fire tells the movement code whether a shot is clear.
// Start at actor_behavior_combat_choose for the choice of combat action.
// Each behavior keeps its state in a slot on the actor's stack. Nearby teammates share a record
// called a prop for each known object or swarm. A prop reference records what the actor knows about an object.

#include "actor_behavior_combat.h"
#include "actor_behavior.h"
#include "actor_behavior_hold_position.h"
#include "actor_behavior_command_script.h"
#include "actor_firing_position_selection.h"
#include "actor_firing_position_update.h"
#include "actor_path_movement.h"
#include "actor_path_maneuvers.h"
#include "actor_path_planning.h"
#include "actor_styles.h"
#include "actor_threat_assessment.h"
#include "actor_unit_management.h"
#include "ai_clump_iterators.h"
#include "ai_clumps.h"
#include "ai_dialogue_requests.h"
#include "ai_visibility_probes.h"
#include "character_tag_accessors.h"
#include "object_datum.h"
#include "object_kinds.h"
#include "object_queries.h"
#include "prop_tracking_samples.h"
#include "vector_magnitudes.h"
#include "structure_cluster_portals.h"
#include "structure_geometry.h"
#include "structure_location.h"
#include "unit_actions.h"
#include "unit_request_dispatch.h"
#include "x87_round.h"

enum
{
	k_combat_child_count = 27
};

#define k_start_crouch_distance 2.5f
#define k_keep_crouch_distance 2.0f
#define k_nearby_fighter_distance_squared 9.0f
#define k_initial_fighter_projection -50.0f
#define k_crouch_rear_limit -0.25f
#define k_crouch_forward_limit 2.0f
#define k_movement_goal_reset_seconds 0.2f
#define k_attack_callout_minimum_seconds 3.0f
#define k_attack_callout_span_seconds 7.0f
#define k_attack_callout_maximum_seconds 10.0f
#define k_attack_callout_target_delay_seconds 10.0f
#define k_aim_near_goal_distance 2.0f
#define k_ground_shot_height 0.05f

// The slot casts give the bytes after the common header their meaning for each behavior.
struct s_combat_slot
{
	s_slot_header header;
	bool should_crouch; /* Requests a crouch at rest so that fighters behind the actor can shoot over it. */
	byte unknown0d[sizeof(s_slot) - 0xd];
};

CHECK_SIZE(s_combat_slot, sizeof(s_slot));

struct s_ranged_attack_slot
{
	s_slot_header header;
	s_actor_firing_position_state attack;
	byte unknown38[sizeof(s_slot) - 0x38];
};
CHECK_SIZE(s_ranged_attack_slot, sizeof(s_slot));
CHECK_OFFSET(s_ranged_attack_slot, attack, 0xc);

// Gives combat high priority when the actor's current target is an enemy.
// @retail 0x1aeb60
short __stdcall actor_behavior_combat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->current_target_prop_ref_index != NONE && prop_node_get(actor->current_target_prop_ref_index)->type == _prop_enemy)
		result = k_actor_priority_high;
	return result;
}

// Decides whether combat goes on. Returns the continue result if the current target is an enemy, or NONE otherwise.
// @retail 0x1aebb0
short __stdcall actor_behavior_combat_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	return actor_behavior_combat_priority(actor_index) > 0 ? g_actor_behavior_result_continue : g_actor_behavior_result_none;
}

// Starts combat and always returns true. Clears the firing position history so the actor can retry old positions.
// @retail 0x1aebd0
bool __stdcall actor_behavior_combat_start(long actor_index, s_slot *slot)
{
	s_combat_slot *state = (s_combat_slot *)slot;
	long position_index = 0;

	// Keep the second lookup after the activity change to preserve the load order.
	actor_get(actor_index)->activity_mode = _activity_alert;
	s_actor_view *actor = actor_get(actor_index);
	actor->position_history_index = k_firing_position_history_count - 1;
	do
	{
		actor->firing_position_history[position_index].reference = g_firing_position_none;
		position_index++;
	}
	while (position_index < k_firing_position_history_count);
	state->should_crouch = false;
	return true;
}

// Chooses how to fight. Returns the type of the next behavior, the continue result to keep the current child or NONE
// to end combat. Also decides whether to request a crouch so that fighters behind the actor can shoot over it.
// @retail 0x1aec30
short __stdcall actor_behavior_combat_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, candidate_slot);

	// Any choice but NONE resets inactivity for a perceived or just-lost target.
	long prop_ref_index = actor->current_target_prop_ref_index;
	if (prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(prop_ref_index);
		if (result != g_actor_behavior_result_none && node->state >= _prop_perceived && node->state <= _prop_just_lost)
			actor->combat_inactivity_ticks = 0;
	}

	// The weapon can request a crouch at rest even when the actor fights alone.
	// The settings lookup returns an untyped pointer to the entry for this weapon.
	long weapon_index = actor_find_active_weapon(actor_index);
	if (weapon_index != NONE)
	{
		s_character_weapon_settings *weapon = (s_character_weapon_settings *)actor_get_character_weapon_settings(
			actor_index, ai_object_get(weapon_index)->definition_index);
		if (weapon && (weapon->flags_low & k_weapon_crouch_at_rest_flag))
			actor->should_crouch_at_rest = true;
	}

	// Only stationary fighters on foot make room for their clump (the group they fight with).
	// Read actor->slots[level] as s_combat_slot. It remembers whether to crouch for nearby
	// fighters between path updates. Keep the byte calculation to preserve the generated code.
	bool *crouch_for_clump = &((s_combat_slot *)((byte *)actor + (long)offsetof(s_actor_view, slots) +
		level * sizeof(s_slot)))->should_crouch;
	if (!actor->is_moving && actor->clump_index != NONE && !actor->is_flying &&
		actor->vehicle_index == NONE && prop_ref_index != NONE)
	{
		if (actor->can_update_path)
		{
			s_prop_observation_view *observation = prop_node_observation(prop_node_get(prop_ref_index));
			// Stay crouched a little closer to the target than the distance needed to start.
			real minimum = *crouch_for_clump ? k_keep_crouch_distance : k_start_crouch_distance;
			vector3f direction;
			vector3d_from_points3d(&actor->position, &observation->position, &direction);
			if (vector3f_normalize_get_length(&direction) > minimum)
			{
				// Project each nearby fighter onto the line to the target. Negative means behind.
				// Only other members outside vehicles with combat on their stack count.
				// Start below every possible projection of a fighter within three units.
				real furthest_forward = k_initial_fighter_projection;
				bool has_nearby_fighter = false;
				s_iterator iterator;
				clump_actor_iterator_begin(actor->clump_index, &iterator);
				s_actor_view *other = clump_actor_iterator_step(&iterator);
				while (other)
				{
					if (other != actor && other->vehicle_index == NONE &&
						actor_behavior_find_level(iterator.index, _behavior_combat) != NONE)
					{
						vector3f offset;
						vector3d_from_points3d(&actor->position, &other->position, &offset);
						if (k_nearby_fighter_distance_squared > length_sq3f(&offset))
						{
							// The separate offsets for distance and projection match the original code.
							vector3f separation;
							vector3d_from_points3d(&actor->position, &other->position, &separation);
							real forward_distance = dot3f(&direction, &separation);
							has_nearby_fighter = true;
							if (forward_distance > furthest_forward)
								furthest_forward = forward_distance;
						}
					}
					other = clump_actor_iterator_step(&iterator);
				}

				// The actor first requests a crouch for the clump if at least one fighter qualifies
				// and every qualifying fighter is at least 0.25 units behind it.
				if (has_nearby_fighter)
				{
					// The flag survives fighters moving ahead or leaving. It clears if the actor
					// moves, flies, enters a vehicle, loses its clump or target, or checks the
					// distance again and finds the target at most two units away.
					// Keep the redundant assignment to match the original's code.
					if (*crouch_for_clump)
					{
						if (furthest_forward >= k_crouch_forward_limit)
							*crouch_for_clump = true;
					}
					else if (k_crouch_rear_limit >= furthest_forward)
						*crouch_for_clump = true;
				}
			}
			else
				*crouch_for_clump = false;
		}
	}
	else
		*crouch_for_clump = false;

	// Being in the player's line of fire or making room for the clump adds to any earlier request.
	// Ranged attack control can still cancel it. Movement decides whether the actor can crouch.
	actor->should_crouch_at_rest = actor->should_crouch_at_rest | (actor->in_player_firing_line | *crouch_for_clump);
	return result;
}

// Gives the ranged attack high priority if the actor can fire and has a perceived or just-lost target
// with at least faint visual detection, or zero otherwise.
// @retail 0x1aef40
short __stdcall actor_behavior_ranged_attack_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor_can_fire(actor_index) && actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *prop_ref = prop_node_get(actor->current_target_prop_ref_index);
		// Both bounds test prop_ref->state. Keep the two separate short reads to match the original's code.
		if (*(short *)((byte *)prop_ref + (long)offsetof(s_prop_node_view, state)) >= _prop_perceived &&
			*(short *)((byte *)prop_ref + (long)offsetof(s_prop_node_view, state)) <= _prop_just_lost &&
			prop_ref->visual_detection_level >= _detection_faint)
			result = k_actor_priority_high;
	}
	return result;
}

// Rounds the tick count and stores it in a short timer.
// Keep the short timer store with the x87 conversion to preserve the original instruction order.
PRIVATE __forceinline void actor_round_timer_ticks(real tick_count, short *timer)
{
	long rounded_ticks;
	__asm
	{
		fld tick_count
		fistp rounded_ticks
	}
	*timer = (short)rounded_ticks;
}

// Starts a ranged attack and always returns true. Schedules a dialogue attempt in three to ten seconds.
// After 0.2 seconds, clears the goal if the actor has reached a firing position and is not flying.
// Adopting a firing position cancels this timer.
// @retail 0x1aefc0
bool __stdcall actor_behavior_ranged_attack_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ranged_attack_slot *state = (s_ranged_attack_slot *)slot;
	dword *seed = &g_random_seeds->deterministic_seed;

	*seed = k_random_multiplier * *seed + k_random_increment;
	real random_fraction = (real)(*seed >> k_random_result_shift) * k_slot_random_scale;
	real callout_seconds = k_attack_callout_minimum_seconds + k_attack_callout_span_seconds * random_fraction;
	real movement_ticks = (real)g_game_time_globals->ticks_per_second * k_movement_goal_reset_seconds;
	actor_round_timer_ticks(movement_ticks, &state->attack.movement_goal_reset_ticks);
	real callout_ticks = g_game_time_globals->ticks_per_second * callout_seconds;
	actor_round_timer_ticks(callout_ticks, &state->attack.dialogue_delay_ticks);
	state->attack.has_failed_search = false;
	state->attack.needs_new_position = false;
	state->attack.cover_pose_type = false;
	state->attack.has_cover_goal = false;
	state->attack.was_pose_requested = false;
	state->attack.is_inside_minimum_range = false;
	// An actor that is not crouching initially suppresses requests to crouch at rest.
	// Moving with a target clears the flag. The line-of-fire check at rest can replace it.
	state->attack.suppresses_crouch = !actor->is_crouching;
	return true;
}

// Decides whether to continue the ranged attack. No target ends it. With a target, an empty search
// before first arrival proposes hold position, which the chooser can override. Otherwise visibility
// below clear ends the attack unless the actor follows a path and wants to keep its claimed firing position.
// @retail 0x1af0a0
short __stdcall actor_behavior_ranged_attack_evaluate(long actor_index, s_slot *slot, s_slot *next_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ranged_attack_slot *state = (s_ranged_attack_slot *)slot;
	s_hold_position_slot *next = (s_hold_position_slot *)next_slot;
	short finished = g_actor_behavior_result_none;
	short result;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *prop_ref = prop_node_get(actor->current_target_prop_ref_index);
		result = g_actor_behavior_result_continue;
		// actor_choose_firing_position sets this flag when a search before the first arrival finds nothing.
		// Finding a cover pose that fits but has no path does not set it.
		if (state->attack.has_failed_search)
		{
			next->hold.position_mode = _hold_position_default_mode;
			next->hold.preferred_position_flags = k_hold_position_alert_flags;
			next->hold.has_custom_settings = true;
			next->hold.ends_on_arrival = true;
			next->hold.needs_new_position = true;
			result = _behavior_hold_position;
		}
		else if (prop_ref->visual_detection_level < _detection_clear &&
			(REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) ||
				!actor_is_following_path(actor_index) || state->attack.needs_new_position))
		{
			result = finished;
		}
	}
	else
		result = finished;
	return result;
}

// Looks up the minimum and maximum distance from the target for fighting with the current weapon.
// Returns true if it finds weapon settings and writes both limits as real values through long pointers.
// Without settings it returns false and leaves both outputs alone.
// The actor's style selects character settings. A positive range choice counts from one.
// Zero or a negative choice uses the style's zero-based default.
// @retail 0x1af530
bool actor_lookup_engagement_limits(long actor_index, long *minimum_range, long *maximum_range)
{
	s_character_weapon_settings *entry = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
	bool result = false;

	if (entry)
	{
		s_ai_style *style = actor_find_style(actor_index);

		*maximum_range = *(long *)&entry->default_maximum_range;
		*minimum_range = *(long *)&entry->default_minimum_range;
		if (style)
		{
			// The range is selected here and loaded as two 32-bit values to match the original's code.
			short range_index = style->block_indices[_style_weapon_range_block] <= 0 ?
				style->default_index : style->block_indices[_style_weapon_range_block] - 1;

			switch (range_index)
			{
			case _weapon_range_first_override:
				*maximum_range = *(long *)&entry->first_override_maximum_range;
				*minimum_range = *(long *)&entry->first_override_minimum_range;
				break;
			case _weapon_range_second_override:
				*maximum_range = *(long *)&entry->second_override_maximum_range;
				*minimum_range = *(long *)&entry->second_override_minimum_range;
				break;
			}
		}
		result = true;
	}
	return result;
}

// Runs the ranged attack's movement and callout timers. After arrival at cover, requests the cover pose once per goal
// unless already peeking.
// Attackers sharing a prop must wait over ten seconds between callout requests, even after a rejection.
// The actor resets its own timer even without a request.
// @retail 0x1afb30
void __stdcall actor_behavior_ranged_attack_tick(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ranged_attack_slot *state = (s_ranged_attack_slot *)slot;

	// Arrival can predate this attack. Only the tick when the timer expires can clear the goal here.
	if (state->attack.movement_goal_reset_ticks > 0)
	{
		state->attack.movement_goal_reset_ticks--;
		if (!state->attack.movement_goal_reset_ticks && actor->has_reached_firing_position && !actor->is_flying)
			actor_reset_movement_goal(actor_index);
	}

	// The actor's timer determines when to check the shared prop. The elapsed time test
	// subtracts even the initial timestamp of NONE.
	state->attack.dialogue_delay_ticks--;
	if (state->attack.dialogue_delay_ticks <= 0)
	{
		if (actor->current_target_prop_ref_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
			s_ai_prop *prop = prop_get(node->prop_index);
			long now = g_game_time_globals->game_time;
			if ((real)(now - prop->last_attack_callout_time) * g_game_time_globals->seconds_per_tick >
				k_attack_callout_target_delay_seconds)
			{
				ai_dialogue_request_actor_line(_dialogue_ranged_attack, actor_index, NULL, node->object_index, NONE);
				prop->last_attack_callout_time = now;
			}
		}
		state->attack.dialogue_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second *
			random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
				k_attack_callout_minimum_seconds, k_attack_callout_maximum_seconds));
	}

	if (state->attack.has_cover_goal && !state->attack.was_pose_requested && state->attack.cover_pose_type &&
		actor_get(actor_index)->route_status == k_route_arrived)
	{
		if (unit_action_get_pose_mode(actor->unit_index).value != _unit_pose_peek)
		{
			// Try to peek only once, even if the unit refuses the request.
			actor_request_cover_pose(actor_index, state->attack.cover_pose_type,
				&state->attack.point, true, &state->attack.cover_facing);
			state->attack.was_pose_requested = true;
		}
	}
}

// Sets the controls of a ranged attack. The actor aims at the target and requests fire at faint visibility or higher.
// Below faint, still aims to fire with no path or less than two units of path left. With a target, movement clears
// crouch suppression.
// @retail 0x1afcf0
void __stdcall actor_behavior_ranged_attack_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ranged_attack_slot *state = (s_ranged_attack_slot *)slot;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *prop_ref = prop_node_get(actor->current_target_prop_ref_index);

		actor->aiming_mode = _actor_aim_requested;
		actor->aiming_direction_type = _actor_direction_target;
		actor->wants_weapon_raised = true;
		if (prop_ref->visual_detection_level >= _detection_faint)
		{
			actor->wants_to_fire = true;
			actor->aiming_mode = _actor_aim_to_fire;
			actor->aiming_direction_type = _actor_direction_target;
		}
		else
		{
			if (!actor_is_following_path(actor_index) || k_aim_near_goal_distance > actor_get_remaining_path_length(actor_index))
			{
				actor->aiming_mode = _actor_aim_to_fire;
				actor->aiming_direction_type = _actor_direction_target;
			}
			if (actor->is_flying)
				actor->can_flight_boost = true;
		}
		if (actor->is_moving)
			state->attack.suppresses_crouch = false;
		if (state->attack.suppresses_crouch)
			actor->should_crouch_at_rest = false;
	}
}

// The chooser evaluates the running child first. Only earlier requests and children allowed
// to interrupt can override its choice. The scan follows list order, includes linked requests
// and stops at the first score above one.
// Only boarding has a retry delay.
s_slot_child g_actor_behavior_combat_child_table[k_combat_child_count] =
{
	{_behavior_evade_trigger, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_cover_pressure, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_cover_vehicle, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_cover_rear, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_cover_passenger, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_cover_outmatched, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_cover_unreachable, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_close_approach, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_boarding_vehicle, k_child_can_interrupt_flag, _vehicle_board_timer, {0}, k_board_retry_seconds, 0, 0},
	{_behavior_cover_proximity, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_infantry_grenade, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_vehicle_grenade, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_stalk, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_vehicle_seek, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_leap_melee, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_melee, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_crouch_trigger, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_ranged_attack, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_driver_evasion, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_vehicle_charging, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_vehicle_combat, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_joint_search, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_target_search, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_squad_area_trigger, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_vehicle_patrol, 0, NONE, {0}, 0.0f, 0, 0}, // Zero flags prevent patrol from interrupting.
	{_behavior_vehicle_area, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_hold_position, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
};

// Both masks allow foot soldiers and passengers. Only the group admits drivers and actors at k_alert_hazard.
long g_actor_behavior_combat_mask = k_alert_states_2_to_9;

s_slot_group_handler g_actor_behavior_combat =
{
	{
		_behavior_combat, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_combat_priority, actor_behavior_combat_evaluate, actor_behavior_combat_start, 0, _behavior_top, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_combat_choose, k_combat_child_count, g_actor_behavior_combat_child_table
};
static c_slot_mask_initializer actor_combat_initialize_mask(g_actor_behavior_combat.head.mask, g_actor_behavior_combat_mask);

long g_actor_behavior_ranged_attack_mask = k_ranged_attack_states;

// The callback type declares a bool. The chooser passes the candidate slot address through evaluate_argument.
// The evaluator needs the full address to write the settings for hold position.
s_slot_action_handler g_actor_behavior_ranged_attack =
{
	{
		_behavior_ranged_attack, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_ranged_attack_priority, (t_slot_evaluate)actor_behavior_ranged_attack_evaluate, actor_behavior_ranged_attack_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_ranged_attack_move, actor_behavior_ranged_attack_tick, actor_behavior_ranged_attack_control
};
static c_slot_mask_initializer actor_ranged_attack_initialize_mask(g_actor_behavior_ranged_attack.head.mask, g_actor_behavior_ranged_attack_mask);

// The target motion buffer takes 0x5c bytes on the stack to match the original's code. The sample uses 0x38.
enum { k_firing_target_motion_size = 0x5c };
struct s_firing_target_motion
{
	s_prop_motion_sample sample;
	byte unknown38[k_firing_target_motion_size - sizeof(s_prop_motion_sample)];
};
CHECK_SIZE(s_firing_target_motion, k_firing_target_motion_size);

// Rates the line of fire to the last observed sight point of a prop. Returns _sight_clear, _sight_blocked_near_source
// for a hit less than one unit from the firing origin on a line at least one unit long, or _sight_blocked for any other
// obstruction.
// @retail 0x1af5c0
short actor_rate_line_of_fire(long actor_index, long prop_ref_index, point3f const *firing_spot, long aim_origin_mode)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *prop_ref = prop_node_get(prop_ref_index);
	// The observation lookup takes the full prop reference behind the node view.
	s_actor_object_observation *observation = prop_observation_get_from_ref((s_prop_ref *)prop_ref);
	long target_object_index = prop_ref->object_index;
	// The pool stores headers. Each header points to a separate object.
	s_object_header_datum *target_header =
		&((s_object_header_datum *)g_object_headers->data)[target_object_index & k_object_pool_index_mask];
	s_object_common_datum *target_object = target_header->object;
	s_firing_target_motion target_motion;
	long ignored_object_index;
	point3f position;
	long cluster_index = NONE;
	{
		point3f base_position = *firing_spot;

		// The original samples the target's motion into target_motion without using the result.
		// Refresh the index and header after sampling, but read the parent through the saved pointer.
		prop_sample_object_motion(target_object_index, &target_motion.sample);
		target_object_index = prop_ref->object_index;
		target_header =
			&((s_object_header_datum *)g_object_headers->data)[target_object_index & k_object_pool_index_mask];

		// The trace ignores the target itself or, for an attached biped, its parent.
		// If a model variant created that object, the trace instead ignores the first object
		// up the parent chain that no model variant created.
		if (target_header->type == _object_kind_biped && target_object->parent_index != NONE)
			ignored_object_index = object_get_controlling_parent(target_object->parent_index);
		else
			ignored_object_index = object_get_controlling_parent(target_object_index);

		// Near the ground, the shot starts 0.05 units above the firing position. Other modes predict the aim origin:
		// for a living biped on foot, its standing or crouching eye height.
		// Prediction can shift a unit's head marker to the new position. _aim_origin_weapon_offset is unsafe
		// for a living biped on foot because it reads the forward vector and offsets passed as null.
		if ((short)aim_origin_mode == _aim_origin_near_ground)
		{
			position = base_position;
			position.z += k_ground_shot_height;
		}
		else
			actor_predict_aim_origin(actor->unit_index, aim_origin_mode, &base_position, NULL, NULL, &position);
	}

	// Map regions (clusters) that cannot see each other block the shot without a trace.
	// When the shooter rides in a vehicle, the trace ignores all vehicles.
	long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, &position);
	if (leaf_index != NONE)
		cluster_index = g_loaded_level_section->leaves[leaf_index].cluster_index;
	return ai_rate_line_of_sight((short)cluster_index, &position, &observation->sight_point,
		observation->location.cluster_index, ignored_object_index, _sight_probe_center, false,
		actor->vehicle_index != NONE, true, NULL);
}
