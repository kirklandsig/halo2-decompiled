// @flags /O2 /arch:SSE /Gr
/* Actors run up to their targets and strike them (_behavior_melee) or leap at them (_behavior_leap_melee).
   Three triggers enable aggressive pursuit and return no replacement behavior. Pursuit makes the actor favor
   ordinary melee over keeping away from danger. The actor decides when to attack and its unit
   (the character it controls) carries out the strike.
   A prop is the group's record of an object or swarm. A prop reference links the actor to a target.
   s_prop_node_view and s_prop_ref are two views of the same prop reference record.
   The observation holds the target's position and motion. It comes from the shared prop or the actor's
   private tracking record. The tracking view holds the threat level and the direction to the target.
   Both lookups need the full reference as an s_prop_ref. prop_view_get_by_index takes its index.
   Start at actor_behavior_melee_move and actor_behavior_leap_melee_move, which run an attack from the approach to
   the strike. actor_melee_initialize_attack at the end estimates the strike's reach and the time to the hit. */

#include "unit_request_dispatch.h"
#include "string_handles.h"
#include <string.h>
#include "base_definitions.h"
#include "damage.h"
#include "layout_checks.h"
#include "actor_behavior.h"
#include "actor_shared_records.h"
#include "props.h"
#include "game_time.h"
#include "ai_actor.h"
#include "vector_products.h"
#include "vector2f_products.h"

#include "actor_behavior_melee.h"
#include "actor_unit_management.h"
#include "random_fraction.h"
#include "character_tag_accessors.h"
#include "actors.h"
#include "ai.h"
#include "game_difficulty_table.h"
#include "actor_behavior_vehicle_melee.h"
#include "vector_magnitudes.h"
#include "actor_path_movement.h"
#include "actor_path_planning.h"
#include "actor_movement_goals.h"
#include "actor_threat_assessment.h"
#include "unit_animation_access.h"
#include "unit_animation_control.h"
#include "game_time_conversion.h"
#include "view_projection_and_weather.h"
#include "actor_behavior_formation.h"
#include "projectiles.h"
#include "x87_round.h"

enum
{
	k_actor_priority_urgent = 4,
	k_aggression_states = 0x7e0, // Alert states 5 through 9 on foot.
	k_melee_states = 0x7c0, // Alert states 6 through 9 on foot.
	k_allow_restricted_strike_flag = 1,
	k_aggressive_pursuit_flag = 2,
	_leap_end_time = 4,
	_melee_cooldown_modifier = 0x15,
	_dialogue_start_melee = 0x1f,
	k_melee_fallback_line = 0x12,
	k_leap_melee_fallback_line = 0x13,
	k_melee_dialogue_priority = 0xd
};

#define k_unlimited_pursuit_distance k_real_max
#define k_rear_strike_cosine -0.4f
#define k_close_strike_distance 0.8f
#define k_strike_facing_cosine 0.8660254f
#define k_leap_gravity_scale 1.0f
#define k_leap_use_high_arc false
#define k_leap_retry_speed_margin 0.03f
#define k_relative_speed_threshold 0.7f
#define k_leap_strike_distance 0.5f
#define k_leap_facing_cosine 0.95f
#define k_after_leap_request_facing_cosine 0.0f
#define k_leap_non_airborne_timeout_seconds 0.5f
#define k_strike_reach_margin 0.2f
#define k_skip_pursuit_flinch_chance 0.5f

// Each running behavior has a slot on the actor's stack. Both melee attacks keep this state there.
// The actor can approach or strike immediately. A jump sets is_leap_pending, then has_requested_leap.
// has_started_strike means that the unit accepted the strike. The evaluator ends the attack before
// the recovery test can set has_recovered.
// should_abort and approach_failed end the attack. next_type is the behavior to try instead, or NONE.
struct s_actor_melee_state
{
	long start_time;
	short next_type;
	bool has_started_strike;
	bool has_recovered;
	bool should_abort;
	char strike_type;
	bool is_attack_restricted;
	bool has_requested_leap; // The controls have received the jump, possibly before takeoff.
	bool is_leap_pending; // The next control update will request the jump.
	byte padding_before_non_airborne_ticks;
	short non_airborne_ticks;
	s_actor_jump_parameters jump_parameters;
	bool is_approaching;
	bool approach_failed;
	bool can_ignore_facing;
	byte padding_before_strike_delay;
	// Both delays estimate the ticks from the start of a strike to its hit. They are not a wait before the strike.
	short strike_delay_ticks;
	short extended_strike_delay_ticks;
	real strike_reach;
	real extended_strike_reach;
};

// The move callbacks test attack flags through the slot before taking a pointer to the attack state after the header.
struct s_actor_melee_slot
{
	s_slot_header header;
	s_actor_melee_state attack;
	byte unused_slot_bytes[k_slot_local_bytes - sizeof(s_actor_melee_state)];
};
CHECK_SIZE(s_actor_melee_state, 0x30);
CHECK_SIZE(s_actor_melee_slot, sizeof(s_slot));
CHECK_OFFSET(s_actor_melee_slot, attack.jump_parameters, 0x1c);
CHECK_OFFSET(s_actor_melee_slot, attack.strike_delay_ticks, 0x30);

bool __stdcall actor_melee_initialize_attack(long actor_index, s_slot *slot, bool is_leap);
short __stdcall actor_behavior_melee_priority(long actor_index);
bool __stdcall actor_behavior_melee_move(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_leap_melee_move(long actor_index, s_slot *slot);

// Enables aggressive pursuit. The actor favors ordinary melee and gives hazard avoidance
// and driver evasion no priority. It can still dive or finish avoiding a hazard.
// @retail 0x1a9b50
short __stdcall actor_behavior_aggression_trigger(long actor_index, s_slot *slot)
{
	actor_set_aggressive_pursuit(actor_index, true);
	return g_actor_behavior_result_none;
}

// Enables aggressive pursuit for the last actor of its behavior class in the group (clump).
// @retail 0x1a9bc0
short __stdcall actor_behavior_lone_aggression_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_index != NONE)
	{
		long other_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		s_actor_view *other;
		do
		{
			if (other_index == NONE)
			{
				actor_set_aggressive_pursuit(actor_index, true);
				break;
			}
			other = actor_get(other_index);
			other_index = other->next_clump_actor_index;
		} while (other == actor || other->behavior_class != actor->behavior_class);
	}
	return g_actor_behavior_result_none;
}

// Enables aggressive pursuit when a hazard is attached to the actor.
// The pursuit flinch is a one-time animation that can cost the actor its weapon.
// If the flinch is still pending, there is a one in two chance of marking it
// as handled so the actor skips it.
// @retail 0x1a9c50
short __stdcall actor_behavior_threat_aggression_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->hazard_type != _hazard_none && actor->is_hazard_attached)
	{
		actor_set_aggressive_pursuit(actor_index, true);
		if (!actor->has_handled_pursuit_action)
		{
			// Keep the seed local so the original compiler expands the draw here.
			dword *seed = &g_random_seeds->deterministic_seed;
			*seed = k_random_multiplier * *seed + k_random_increment;
			if (k_skip_pursuit_flinch_chance > (real)(*seed >> k_random_result_shift) * k_slot_random_scale)
				actor->has_handled_pursuit_action = true;
		}
	}
	return g_actor_behavior_result_none;
}

// Decides whether the attack goes on. Returns next_type if that behavior may run, so a leap can give way to ordinary
// melee. Otherwise ends the attack with NONE if a strike has started or the behavior is disabled.
// In all other cases returns the continue result.
// @retail 0x1a9cf0
short __stdcall actor_behavior_melee_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_result_continue;
	s_actor_melee_slot *state = (s_actor_melee_slot *)slot;
	short type = state->attack.next_type;

	if (type >= 0 && type < k_slot_type_count)
	{
		// This form tests the mask directly. slot_type_enabled shifts the word instead.
		s_slot_handler *handler = g_actor_behavior_handler_table[type];
		if (handler->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
			(handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
			(g_actor_behavior_allowed_types[type >> k_behavior_type_word_shift] & (1 << (type & k_behavior_type_bit_mask))) != 0)
		{
			result = state->attack.next_type;
			if (result != g_actor_behavior_result_continue)
				goto done;
		}
	}
	if (g_actor_behavior_handler_table[state->header.type]->disabled_decision_stamp == g_actor_behavior_decision_stamp ||
		state->attack.has_started_strike)
		result = g_actor_behavior_result_none;
done:
	return result;
}

// Renews the approach to the target with the given goal radius. Swarms and actors unable
// to update paths skip this step. Otherwise clears approach_failed even when idle.
// Failure clears approaching, sets approach_failed, requests a stop and blocks path updates this tick.
// @retail 0x1a9d80
void actor_melee_update_approach(long actor_index, real distance, bool *approaching, bool *approach_failed)
{
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->is_swarm && actor->can_update_path)
	{
		*approach_failed = false;
		if (*approaching)
		{
			actor_reset_movement_goal(actor_index);
			if (!actor_set_prop_goal(actor_index, actor->current_target_prop_ref_index, distance, true))
			{
				*approach_failed = true;
				*approaching = false;
				actor_hold_position(actor_index);
				// As in the original, this skips the next reachability check this tick.
				actor_get(actor_index)->can_update_path = false;
			}
		}
	}
}

// Marks the target as unreachable if it is out of range and the approach failed or no valid route gets close enough.
// Otherwise clears the mark. Either way it recalculates the target's score. Only a tracked target at threat level
// _threat_perceived or higher counts. Swarms skip this check. Other actors must be able to fire and update their paths.
// @retail 0x1a9e00
void actor_melee_update_target_reachability(long actor_index, real distance, bool approach_failed)
{
	if (actor_can_fire(actor_index))
	{
		s_actor_view *actor = actor_get(actor_index);

		if (!actor->is_swarm && actor->can_update_path)
		{
			long prop_ref_index = actor->current_target_prop_ref_index;

			if (prop_ref_index != NONE)
			{
				s_prop_tracking_view *view = prop_view_get_by_index(prop_ref_index);

				if (view && view->threat_level >= _threat_perceived)
				{
					bool is_unreachable = false;

					if (prop_node_get(prop_ref_index)->distance > distance &&
						(approach_failed || !actor_has_valid_route(actor_index) || actor->path_destination_gap > distance))
					{
						is_unreachable = true;
					}
					prop_mark_unreachable(prop_ref_index, actor_index, is_unreachable);
				}
			}
		}
	}
}

// Sets the controls of ordinary melee. The actor aims at the target. The timer that
// keeps it crouched in a player's line of fire is cancelled.
// Requests precise facing while the actor follows a valid path, even during a pause.
// The repeated assignments are written this way to match the original's code.
// @retail 0x1aa6e0
void __stdcall actor_behavior_melee_face_target(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = _actor_aim_to_fire;
	actor->aiming_direction_type = _actor_direction_target;
	s_actor_view *current_actor = actor_get(actor_index);
	if (current_actor->has_valid_path)
	{
		if (current_actor->route_status == k_route_following)
		{
			actor->firing_line_crouch_ticks = 0;
			actor->requests_precise_facing = true;
		}
		else
			actor->firing_line_crouch_ticks = 0;
	}
	else
		actor->firing_line_crouch_ticks = 0;
}

// Starts ordinary melee and returns true on success. The airborne flag must be clear,
// as it can be for a biped off the ground for under 0.2 seconds or held up by a pose.
// A successful start enables aggressive pursuit when the melee settings call for it.
// @retail 0x1aa990
bool __stdcall actor_behavior_melee_start(long actor_index, s_slot *slot)
{
	bool result = false;

	if (!actor_get(actor_index)->is_airborne)
	{
		result = actor_melee_initialize_attack(actor_index, slot, false);
		if (result)
		{
			// The style lookup returns the chosen melee settings as a void pointer.
			s_character_melee_settings *settings =
				(s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
			if (settings && (settings->flags & k_aggressive_pursuit_flag))
				actor_set_aggressive_pursuit(actor_index, true);
		}
	}
	return result;
}

// Says how much the actor wants to leap at its target. The target must be in range and the wait after the last leap
// (cooldown) over.
// A flying target waives the minimum distance and gives an eligible leap urgent priority
// without a draw if the actor cannot fire.
// Other eligible leaps get high priority by chance.
// @retail 0x1aa9f0
short __stdcall actor_behavior_leap_melee_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ai_object *unit = ai_object_get(actor->unit_index);
	s_character_melee_settings *settings = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
	short result = k_actor_priority_none;

	if (!(unit->ai_combat_flags & k_combat_restriction_restrict_melee) && settings && actor->current_target_prop_ref_index != NONE &&
		settings->leap_probability >= g_math_real_zero && !actor->is_flying &&
		(actor->times[_leap_end_time] == NONE || (real)(g_game_time_globals->game_time - actor->times[_leap_end_time]) *
			g_game_time_globals->seconds_per_tick > settings->leap_cooldown_time))
	{
		long unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index))
		{
			// The observation needs the full reference behind the node view.
			// Switching to prop_ref_get can change which calls the original compiler inlines.
			s_prop_ref *prop_ref = (s_prop_ref *)prop_node_get(actor->current_target_prop_ref_index);
			s_actor_object_observation *target = prop_observation_get_from_ref(prop_ref);
			if (prop_ref->visual_detection_level >= _detection_faint)
			{
				if ((target->is_flying || prop_ref->distance > settings->minimum_leap_distance) &&
					settings->maximum_leap_distance > prop_ref->distance)
				{
					if (target->is_flying && !actor_can_fire(actor_index))
						result = k_actor_priority_urgent;
					else if (ai_probability_per_tick(settings->leap_probability) >
						random_draw_fraction(&g_random_seeds->deterministic_seed))
						result = k_actor_priority_high;
				}
			}
		}
	}
	return result;
}

// Counts ticks with the airborne flag clear between the leap request and the strike.
// Takeoff can count at first. Airborne ticks pause the count.
// @retail 0x1ab2c0
void __stdcall actor_behavior_leap_melee_tick(long actor_index, s_slot *slot)
{
	s_actor_melee_slot *state = (s_actor_melee_slot *)slot;

	if (state->attack.has_requested_leap && !state->attack.has_started_strike && !actor_get(actor_index)->is_airborne)
		state->attack.non_airborne_ticks++;
}

// Sets the controls of a leap attack. The actor aims at the target and, if a leap is pending, requests the jump with
// its direction and speeds.
// @retail 0x1ab300
void __stdcall actor_behavior_leap_melee_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_melee_slot *state = (s_actor_melee_slot *)slot;

	actor_behavior_melee_face_target(actor_index, slot);
	if (state->attack.is_leap_pending)
	{
		actor->has_pending_jump = true;
		actor->uses_preparation_animation = true;
		actor->has_jump_direction = true;
		// Each dword copies the bits of one float.
		// Preserve the four dword copies. A struct assignment lets the compiler combine them.
		*(dword *)&actor->jump_parameters.jump_direction.x =
			*(dword const *)&state->attack.jump_parameters.jump_direction.x;
		*(dword *)&actor->jump_parameters.jump_direction.y =
			*(dword const *)&state->attack.jump_parameters.jump_direction.y;
		*(dword *)&actor->jump_parameters.horizontal_jump_speed =
			*(dword const *)&state->attack.jump_parameters.horizontal_jump_speed;
		*(dword *)&actor->jump_parameters.vertical_jump_speed =
			*(dword const *)&state->attack.jump_parameters.vertical_jump_speed;
		state->attack.has_requested_leap = true;
		state->attack.is_leap_pending = false;
		state->attack.non_airborne_ticks = 0;
	}
}

// Initializes a leap and returns true if combat restrictions allow it and melee settings exist.
// The rising melee animation's primary event sets the strike delay, zero if either is missing.
// @retail 0x1ab380
bool __stdcall actor_behavior_leap_melee_start(long actor_index, s_slot *slot)
{
	return actor_melee_initialize_attack(actor_index, slot, true);
}

// Records when the leap attack ends, so that another leap has to wait.
// @retail 0x1ab3a0
void __stdcall actor_behavior_leap_melee_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->times[_leap_end_time] = g_game_time_globals->game_time;
}

long g_actor_behavior_aggression_mask = k_aggression_states;

s_slot_trigger_handler g_actor_behavior_aggression =
{
	_behavior_aggression_trigger, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_aggression_trigger
};
static c_slot_mask_initializer actor_aggression_initialize_mask(g_actor_behavior_aggression.mask,
	g_actor_behavior_aggression_mask);

s_slot_trigger_handler g_actor_behavior_lone_aggression =
{
	_behavior_lone_aggression, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
		actor_behavior_lone_aggression_trigger
};

s_slot_trigger_handler g_actor_behavior_threat_aggression =
{
	_behavior_threat_aggression, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
		actor_behavior_threat_aggression_trigger
};

long g_actor_behavior_melee_mask = k_melee_states;

s_slot_action_handler g_actor_behavior_melee =
{
	{
		_behavior_melee, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_melee_priority, actor_behavior_melee_evaluate, actor_behavior_melee_start,
			actor_behavior_melee_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_melee_move, 0, actor_behavior_melee_face_target
};
static c_slot_mask_initializer actor_melee_initialize_mask(g_actor_behavior_melee.head.mask, g_actor_behavior_melee_mask);

long g_actor_behavior_leap_melee_mask = k_melee_states;

s_slot_action_handler g_actor_behavior_leap_melee =
{
	{
		_behavior_leap_melee, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_leap_melee_priority, actor_behavior_melee_evaluate, actor_behavior_leap_melee_start,
			actor_behavior_leap_melee_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_leap_melee_move, actor_behavior_leap_melee_tick, actor_behavior_leap_melee_control
};
static c_slot_mask_initializer actor_leap_melee_initialize_mask(g_actor_behavior_leap_melee.head.mask,
	g_actor_behavior_leap_melee_mask);

// Pursues the target and returns true while the attack can continue.
// At close range the actor can strike behind it or try a forward strike without predicting the target's motion.
// Farther away it tests the predicted position against ordinary reach, then extended reach if available.
// @retail 0x1aa0d0
bool __stdcall actor_behavior_melee_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_melee_settings *settings = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
	if (settings && !((s_actor_melee_slot *)slot)->attack.has_recovered &&
		!((s_actor_melee_slot *)slot)->attack.should_abort && !((s_actor_melee_slot *)slot)->attack.approach_failed)
	{
		// Check the pursuit limits while the actor is still closing on the target.
		s_actor_melee_state *state = &((s_actor_melee_slot *)slot)->attack;
		s_prop_node_view *target_prop = NULL;
		if (actor->current_target_prop_ref_index != NONE)
		{
			real current_time = (real)g_game_time_globals->game_time;
			real maximum_distance = k_unlimited_pursuit_distance;
			target_prop = prop_node_get(actor->current_target_prop_ref_index);
			if (!state->has_started_strike)
			{
				/* The pursuit distance is set only for an actor that cannot fire but tested only for one that
				   can fire, so here it never ends the pursuit. */
				if (!actor->is_pursuing_aggressively && !actor_can_fire(actor_index))
					maximum_distance = settings->pursuit_range;
				if (!actor->is_pursuing_aggressively && actor_can_fire(actor_index))
				{
					if (target_prop->distance > maximum_distance && actor_can_fire(actor_index))
						state->should_abort = true;
					else if (current_time >= (real)(state->start_time +
						game_time_seconds_to_ticks(settings->maximum_pursuit_time)))
						state->should_abort = true;
					else
						state->is_approaching = true;
				}
				else
				{
					state->should_abort = false;
					state->is_approaching = true;
				}
			}
		}
		else
		{
			state->is_approaching = false;
			state->should_abort = true;
		}

		// This would wait for the animation to release the unit, but it is not reached with a started strike.
		// actor_behavior_melee_evaluate runs before each later move and ends the attack once a strike has started.
		if (state->has_started_strike)
		{
			long unit_index = actor->unit_index;
			state->has_recovered = !unit_animation_blocks_new_action(unit_index);
		}
		else if (target_prop)
		{
			s_actor_object_observation *target_motion = prop_observation_get_from_ref((s_prop_ref *)target_prop);
			s_prop_tracking_view *target_view = prop_view_get_from_ref((s_prop_ref *)target_prop);
			long unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				vector3f const *direction_to_target = &target_view->direction_to_object;
				vector3f strike_direction;

				// At close range a rear strike can take the target without turning around.
				if (k_rear_strike_cosine > dot3f(&target_view->direction_to_object, &actor->forward) &&
					settings->strike_range > target_prop->distance && !actor->is_airborne &&
					unit_animation_has_action(actor->unit_index, _string_id_current, _animation_melee_variant_1) &&
					!state->is_attack_restricted)
				{
					// The actor faces away from the target. Only the horizontal components go into the request.
					state->strike_type = _actor_strike_rear;
					strike_direction.i = -1.0f * direction_to_target->i;
					strike_direction.j = -1.0f * direction_to_target->j;
				}
				else if (k_close_strike_distance > target_prop->distance)
				{
					strike_direction = *direction_to_target;
					state->strike_type = state->is_attack_restricted ? _actor_strike_restricted : _actor_strike_normal;
				}
				else
				{
					// Lead is the fraction of the strike delay used to predict the target's position.
					// It is 1 for motion directly away and 0 for motion directly toward the actor.
					real target_distance;
					real lead_fraction = 0.0f;
					real target_speed = magnitude3d(&target_motion->velocity);
					if (target_speed > 0.0f)
						lead_fraction = (1.0f + dot3f(&target_view->direction_to_object,
							&target_motion->velocity) / target_speed) * 0.5f;
					point3f predicted;
					real lead_time = (real)state->strike_delay_ticks * g_game_time_globals->seconds_per_tick * lead_fraction;
					point_offset_along_vector(&target_motion->position, &target_motion->velocity, lead_time, &predicted);
					vector3d_from_points3d(&actor->position, &predicted, &strike_direction);
					// Use zero distance if the predicted direction is more than 90 degrees
					// from the current direction to the target.
					if (0.0f > dot3f(direction_to_target, &strike_direction))
					{
						strike_direction = *direction_to_target;
						target_distance = 0.0f;
					}
					else
					{
						target_distance = vector3f_normalize_get_length(&strike_direction);
						if (target_distance == 0.0f)
							strike_direction = *direction_to_target;
					}

					// If the normal strike falls short, predict again at the extended strike time.
					if (state->strike_reach > target_distance)
						state->strike_type = state->is_attack_restricted ? _actor_strike_restricted : _actor_strike_normal;
					else if (state->extended_strike_reach > 0.0f && !state->is_attack_restricted)
					{
						vector3f extended_direction;
						point3f extended_prediction;
						lead_time = (real)state->extended_strike_delay_ticks * g_game_time_globals->seconds_per_tick *
							lead_fraction;
						point_offset_along_vector(&target_motion->position, &target_motion->velocity, lead_time,
							&extended_prediction);
						vector3d_from_points3d(&actor->position, &extended_prediction, &extended_direction);
						if (!(state->extended_strike_reach > vector3f_normalize_get_length(&extended_direction)))
							goto update_movement;
						state->strike_type = _actor_strike_extended;
						strike_direction = extended_direction;
					}
					else
						goto update_movement;
				}

				// Check the horizontal direction of forward strikes. When facing matters, a level actor must strike
				// within 30 degrees of its heading.
				if (!state->can_ignore_facing && (state->strike_type == _actor_strike_normal ||
					state->strike_type == _actor_strike_restricted || state->strike_type == _actor_strike_extended))
				{
					vector2f horizontal_direction;
					horizontal_direction.xy = strike_direction.xy;
					// The dot product uses only the first two components of the actor's forward vector.
					if (normalize2d(&horizontal_direction.xy) > 0.0f &&
						k_strike_facing_cosine > dot_product2d((vector2f const *)&actor->forward, &horizontal_direction))
						goto update_movement;
				}

				// If the horizontal direction fails to normalize, try the actor's heading, then positive x.
				s_unit_request request;
				memset(&request, 0, sizeof(request));
				request.melee_animation.animation_variant = state->strike_type;
				request.type = _unit_request_melee;
				// Copy only the horizontal heading into request.melee_animation.facing.xy.
				// Both addresses below are &request.melee_animation.facing.xy.
				// Keep byte addressing for the local request's stack layout.
				*(point2f *)((byte *)&request + (long)offsetof(s_unit_request, melee_animation.facing.xy)) =
					strike_direction.xy;
				request.melee_animation.has_melee_facing = true;
				point2f *request_facing = (point2f *)((byte *)&request +
					(long)offsetof(s_unit_request, melee_animation.facing.xy));
				if (normalize2d(request_facing) == 0.0f)
				{
					*request_facing = actor->forward.xy;
					if (normalize2d(request_facing) == 0.0f)
						*request_facing = g_real_math_unit_i2d->xy;
				}
				if (unit_request_dispatch(actor->unit_index, &request))
				{
					unit_dialogue_submit_fallback_then_entry(k_melee_fallback_line, NONE, actor->unit_index,
						k_melee_dialogue_priority, NULL);
					state->has_started_strike = true;
				}
			}
		}

	update_movement:
		// Request a stop for the strike or update the approach and check reachability.
		if (state->has_started_strike)
		{
			state->approach_failed = false;
			actor_hold_position(actor_index);
		}
		else
			actor_melee_update_approach(actor_index, settings->strike_range, &state->is_approaching, &state->approach_failed);
		if (!state->has_started_strike)
			actor_melee_update_target_reachability(actor_index, settings->strike_range, state->approach_failed);
		if (!state->should_abort && !state->has_recovered && !state->approach_failed)
		{
			return true;
		}
	}
	return false;
}

// Updates the leap attack and returns true if the attack is still active on entry.
// Recovery, abort or approach failure takes effect on the next call.
// Preparing a leap or strike assumes the melee settings and tracked target are still available.
// The actor closes on the target and uses its predicted distance to decide whether to leap at its current position.
// Before a strike starts or a leap is pending or requested, a nonflying target inside the minimum distance
// prompts ordinary melee. A prediction alone can abort the leap without requesting a switch.
// @retail 0x1aab50
bool __stdcall actor_behavior_leap_melee_move(long actor_index, s_slot *slot)
{
	bool result;
	if (((s_actor_melee_slot *)slot)->attack.has_recovered)
		result = false;
	else
	{
		result = !((s_actor_melee_slot *)slot)->attack.should_abort && !((s_actor_melee_slot *)slot)->attack.approach_failed;
		if (result)
		{
			s_actor_melee_state *state = &((s_actor_melee_slot *)slot)->attack;
			s_actor_view *actor = actor_get(actor_index);
			s_character_melee_settings *settings = (s_character_melee_settings *)actor_get_character_melee_settings(
				actor_index);
			s_prop_node_view *target_prop = NULL;

			// Before a leap or strike, the pursuit range stops only an aggressive pursuer that can fire.
			// Other actors have no distance limit here. Then consider ordinary melee against a close nonflying target.
			if (settings)
			{
				if (actor->current_target_prop_ref_index != NONE)
				{
					target_prop = prop_node_get(actor->current_target_prop_ref_index);
					real maximum_distance = k_unlimited_pursuit_distance;
					bool can_request_melee_switch = true;
					if (!state->has_started_strike && !state->has_requested_leap && !state->is_leap_pending)
					{
						if (actor->is_pursuing_aggressively || !actor_can_fire(actor_index))
							maximum_distance = settings->pursuit_range;
						if (target_prop->distance > maximum_distance && actor_can_fire(actor_index))
						{
							state->should_abort = true;
							goto update_attack;
						}
					}
					else
						can_request_melee_switch = false;
					state->is_approaching = true;
					if (can_request_melee_switch && !prop_observation_get_from_ref((s_prop_ref *)target_prop)->is_flying &&
						settings->minimum_leap_distance > target_prop->distance)
					{
						state->next_type = _behavior_melee;
						state->should_abort = true;
					}
				}
				else
					state->is_approaching = false;
			}

		update_attack:
			// An abort set above takes effect on the next call. This call can still prepare a leap or strike.
			// As in the running strike, the evaluator ends the attack before the recovery test can run.
			if (state->has_started_strike)
				state->has_recovered = actor->unit_index == NONE || !unit_animation_blocks_new_action(actor->unit_index);
			else if (!state->is_leap_pending)
			{
				s_actor_object_observation *target_motion = prop_observation_get_from_ref((s_prop_ref *)target_prop);
				s_prop_tracking_view *target_view = prop_view_get_from_ref((s_prop_ref *)target_prop);
				bool should_strike = false;
				vector3f strike_direction;
				if (k_close_strike_distance > target_prop->distance)
				{
					strike_direction = target_view->direction_to_object;
					should_strike = true;
				}
				else
				{
					// Motion away from the attacker increases the lead, as in ordinary melee.
					real target_speed = (real)sqrt(length_sq3f(&target_motion->velocity));
					s_ai_object *attacker_unit = ai_object_get(actor->unit_index);
					real lead_fraction = 0.0f;
					if (target_speed > 0.0f)
						lead_fraction = (1.0f + dot3f(&target_motion->velocity,
							&target_view->direction_to_object) / target_speed) * 0.5f;
					long delay_ticks = state->strike_delay_ticks;
					point3f predicted;
					point_offset_along_vector(&target_motion->position, &target_motion->velocity, (real)delay_ticks *
						g_game_time_globals->seconds_per_tick * lead_fraction, &predicted);
					vector3d_from_points3d(&actor->position, &predicted, &strike_direction);
					real target_distance;
					if (0.0f > dot3f(&target_view->direction_to_object, &strike_direction))
					{
						target_distance = 0.0f;
						strike_direction = target_view->direction_to_object;
					}
					else
					{
						target_distance = vector3f_normalize_get_length(&strike_direction);
						if (target_distance == 0.0f)
							strike_direction = target_view->direction_to_object;
					}

					// Use the predicted range to decide when to launch at the current position.
					if (!state->has_requested_leap)
					{
						if (settings->minimum_leap_distance > target_distance &&
							!prop_is_marked_unreachable(actor->current_target_prop_ref_index) && !target_motion->is_flying)
						{
							state->should_abort = true;
						}
						else if (settings->maximum_leap_distance > target_distance)
						{
							// Both attempts use normal gravity and the low arc (the shorter flight).
							// If the low arc fails and the minimum launch speed is below the retry limit, retry just
							// above that minimum.
							real speed = settings->launch_speed;
							real arc_vertical_speed;
							real arc_horizontal_speed;
							real minimum_speed;
							vector3f arc_direction;
							if (projectile_solve_ballistic_arc(speed, k_leap_gravity_scale,
								&actor->position, &target_motion->position, &minimum_speed, NULL, NULL,
								k_leap_use_high_arc, &arc_direction, NULL, NULL, NULL,
								&arc_vertical_speed, &arc_horizontal_speed) ||
								(settings->maximum_retry_launch_speed > minimum_speed &&
									projectile_solve_ballistic_arc(minimum_speed + k_leap_retry_speed_margin,
										k_leap_gravity_scale, &actor->position, &target_motion->position,
										NULL, NULL, NULL, k_leap_use_high_arc, &arc_direction, NULL, NULL, NULL,
										&arc_vertical_speed, &arc_horizontal_speed)))
							{
								if (normalize2d(&arc_direction.xy) == 0.0f)
								{
									arc_direction = actor->forward;
									if (normalize2d(&arc_direction.xy) == 0.0f)
										arc_direction = *g_real_math_forward3d;
								}
								state->jump_parameters.horizontal_jump_speed = arc_horizontal_speed;
								state->is_leap_pending = true;
								state->jump_parameters.jump_direction = arc_direction.xy;
								state->jump_parameters.vertical_jump_speed = arc_vertical_speed;
							}
						}
					}
					/* can_ignore_facing is cleared when the attack starts and never set in this file. */
					else if (state->can_ignore_facing)
					{
						if (state->strike_reach > target_distance)
							should_strike = true;
						// The distance cannot be negative, so the speed test never runs, as in the original.
						else if (0.0f > target_distance)
						{
							vector3f relative_velocity;
							vector3d_from_points3d(&attacker_unit->velocity.xyz,
								&target_motion->velocity.xyz, &relative_velocity);
							if (dot3f(&relative_velocity, &strike_direction) > k_relative_speed_threshold)
								should_strike = true;
						}
					}
					else
					{
						// Account for the attacker's motion along the strike direction before contact.
						if (k_leap_strike_distance > target_distance -
							dot3f(&strike_direction, &attacker_unit->velocity) * (real)delay_ticks *
							g_game_time_globals->seconds_per_tick)
							should_strike = true;
					}
				}

				// Poor alignment with the strike direction cancels a pending leap and delays the strike.
				if (state->is_leap_pending || (should_strike && !state->can_ignore_facing))
				{
					point2f horizontal_direction = strike_direction.xy;
					if (normalize2d(&horizontal_direction) > 0.0f)
					{
						/* For an actor facing level, the limit is about 18 degrees before the leap request
						   and 90 degrees after. The test uses the horizontal part of the actor's forward
						   vector without normalizing it. */
						real minimum_alignment = state->has_requested_leap ?
							k_after_leap_request_facing_cosine : k_leap_facing_cosine;
						if (minimum_alignment > actor->forward.i * horizontal_direction.x + actor->forward.j *
							horizontal_direction.y)
						{
							state->is_leap_pending = false;
							goto update_movement;
						}
					}
				}

				// The unit can choose a rising or airborne animation instead of the normal strike.
				if (should_strike)
				{
					s_unit_request request;
					memset(&request, 0, sizeof(request));
					request.melee_animation.animation_variant = _actor_strike_normal;
					request.type = _unit_request_melee;
					// request_facing points to request.melee_animation.facing.xy.
					// As in the running strike, keep the byte offset for the local request's stack layout.
					point2f *request_facing = (point2f *)((byte *)&request +
						(long)offsetof(s_unit_request, melee_animation.facing.xy));
					*request_facing = strike_direction.xy;
					request.melee_animation.has_melee_facing = true;
					if (normalize2d(request_facing) == 0.0f)
					{
						*request_facing = actor->forward.xy;
						if (normalize2d(request_facing) == 0.0f)
							*request_facing = g_real_math_unit_i2d->xy;
					}
					if (unit_request_dispatch(actor->unit_index, &request))
					{
						unit_dialogue_submit_fallback_then_entry(k_leap_melee_fallback_line, NONE, actor->unit_index,
							k_melee_dialogue_priority, NULL);
						state->has_started_strike = true;
					}
				}
			}

		update_movement:
			// The leap request switches the timeout from pursuit time to ticks with the airborne flag clear.
			long current_time = g_game_time_globals->game_time;
			if (!state->has_started_strike && !state->is_leap_pending)
			{
				if (state->has_requested_leap)
				{
					// The half second can include ticks both before and after the flight.
					if ((real)state->non_airborne_ticks * g_game_time_globals->seconds_per_tick >
						k_leap_non_airborne_timeout_seconds)
						state->should_abort = true;
				}
				else
				{
					long pursuit_ticks = real_to_long((real)g_game_time_globals->ticks_per_second *
						settings->maximum_pursuit_time);
					if (current_time >= state->start_time + pursuit_ticks)
						state->should_abort = true;
				}
			}

			// Update the approach route only until a strike starts or a leap is pending or requested.
			if (!state->has_started_strike && !state->has_requested_leap && !state->is_leap_pending)
				actor_melee_update_approach(actor_index, settings->minimum_leap_distance, &state->is_approaching,
					&state->approach_failed);
			else
				actor_hold_position(actor_index);
			if (!state->has_requested_leap && !state->is_leap_pending && !state->has_started_strike)
				actor_melee_update_target_reachability(actor_index, state->strike_reach, state->approach_failed);
		}
	}
	return result;
}

// Says how much the actor wants to strike its current target.
// For an eligible target, aggressive pursuit takes precedence and gives high priority.
// Otherwise an actor that cannot fire gets urgent priority. A close target behind the actor
// also earns urgent priority if the airborne flag is clear and a rear strike animation exists.
// After cooldown, a target in initiation range outside a vehicle can earn high priority by chance.
// @retail 0x1a9ec0
short __stdcall actor_behavior_melee_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_melee_settings *settings = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
	long result = k_actor_priority_none;
	if (settings && actor->current_target_prop_ref_index != NONE && !prop_is_marked_unreachable(actor->current_target_prop_ref_index))
	{
		long unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index))
		{
			s_ai_object *unit = ai_object_get(actor->unit_index);
			if (!(unit->ai_combat_flags & k_combat_restriction_restrict_melee) ||
				(!(unit->ai_combat_flags & k_combat_restriction_no_firing) &&
				(settings->flags & k_allow_restricted_strike_flag)))
			{
				s_prop_node_view *target_prop = prop_node_get(actor->current_target_prop_ref_index);
				s_actor_object_observation *target_state = prop_observation_get_from_ref((s_prop_ref *)target_prop);
				s_prop_tracking_view *target_view = prop_view_get_from_ref((s_prop_ref *)target_prop);
				vector3f const *facing = &actor->forward;
				// Only flying attackers consider flying targets for ordinary melee.
				if ((actor->is_flying || !target_state->is_flying) && target_prop->visual_detection_level >= _detection_faint)
				{
					// Aggressive pursuit skips the checks for urgent strikes.
					if (actor->is_pursuing_aggressively)
						result = k_actor_priority_high;
					else
					{
						// Inability to fire or a possible rear strike bypasses cooldown, even if restrictions block the
						// strike.
						bool use_urgent_priority = !actor_can_fire(actor_index) || (target_view &&
							settings->strike_range > target_prop->distance &&
							k_rear_strike_cosine > target_view->direction_to_object.k * facing->k +
								target_view->direction_to_object.j * facing->j + target_view->direction_to_object.i * facing->i &&
							!actor->is_airborne && unit_animation_has_action(actor->unit_index, _string_id_current,
								_animation_melee_variant_1));
						if (use_urgent_priority)
						{
							result = k_actor_priority_urgent;
						}
						else if (target_state->vehicle_index == NONE && settings->initiation_range >= target_prop->distance &&
							(actor->times[k_melee_timer] == NONE ||
								(real)(game_time_clock_tick_count() - actor->times[k_melee_timer]) *
								g_game_time_globals->seconds_per_tick >
								game_get_campaign_modifier(_melee_cooldown_modifier) * settings->cooldown_time))
						{
							// Ordinary attacks get a fresh chance each eligible tick.
							real attack_chance = ai_probability_per_tick(settings->attack_probability);
							if (attack_chance > random_draw_fraction(&g_random_seeds->deterministic_seed))
								result = k_actor_priority_high;
						}
					}
				}
			}
		}
	}
	return (short)result;
}

// Prepares either melee attack. Resets its state, sets the strike timing and reach and requests a callout if there is
// a target. Returns true if combat restrictions allow the attack and melee settings are present.
// With melee restricted but firing allowed, the restriction test itself needs the settings.
// Leaps use configured reach. Running strikes can gain reach from the actor's radius
// and the animation's travel up to the hit. That travel adds up one movement value per frame,
// which can mix movement on different axes and turns.
// @retail 0x1aa750
bool __stdcall actor_melee_initialize_attack(long actor_index, s_slot *slot, bool is_leap)
{
	bool result;
	s_actor_view *actor = actor_get(actor_index);
	s_character_melee_settings *settings = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
	s_actor_melee_state *state = &((s_actor_melee_slot *)slot)->attack;
	s_ai_object *unit = ai_object_get(actor->unit_index);
	result = false;
	if (!((unit->ai_combat_flags & k_combat_restriction_restrict_melee) &&
		((unit->ai_combat_flags & k_combat_restriction_no_firing) || !(settings->flags & k_allow_restricted_strike_flag))))
	{
		short event_ticks = 0;
		short duration_ticks = 0;
		real event_travel = 0.0f;
		real total_travel = 0.0f;

		// The animation used to estimate timing and reach can differ from the one played.
		memset(state, 0, sizeof(s_actor_melee_state));
		state->start_time = g_game_time_globals->game_time;
		state->next_type = NONE;
		state->is_attack_restricted = (unit->ai_combat_flags & k_combat_restriction_restrict_melee) != 0;
		state->extended_strike_delay_ticks = 0;
		state->extended_strike_reach = 0.0f;
		if (settings)
		{
			state->strike_reach = settings->strike_range;
			long unit_index = actor->unit_index;
			long animation_set = is_leap ? _animation_melee_rising : state->is_attack_restricted ?
				_animation_melee_variant_2 : _animation_melee;
			if (unit_animation_get_timing(unit_index, _string_id_current, animation_set, &event_ticks, &event_travel,
				&duration_ticks, &total_travel))
			{
				short delay_ticks = event_ticks;
				/* Without a hit event, use half the animation time and travel for the ordinary
				   strike. For a leap, use zero time and travel. */
				if (delay_ticks == NONE)
				{
					if (is_leap)
					{
						event_travel = 0.0f;
						delay_ticks = 0;
					}
					else
					{
						delay_ticks = duration_ticks / 2;
						event_travel = total_travel * 0.5f;
					}
				}
				state->strike_delay_ticks = delay_ticks;
			}
			else
				state->strike_delay_ticks = 0;
			state->strike_type = _actor_strike_normal;
			if (actor->current_target_prop_ref_index != NONE)
				ai_dialogue_request_actor_line(_dialogue_start_melee, actor_index, NULL,
					prop_node_get(actor->current_target_prop_ref_index)->object_index, NONE);

			// Include travel up to the hit and check for a longer strike, which restricted attacks never use.
			if (!is_leap)
			{
				// The movement lookup returns the address of the settings as a long.
				s_character_movement_view *movement_settings =
					(s_character_movement_view *)character_movement_settings_get(actor->character_index);
				real animation_reach = 0.0f;
				if (movement_settings)
					animation_reach = movement_settings->radius + k_strike_reach_margin;
				animation_reach += event_travel;
				state->strike_reach = state->strike_reach > animation_reach ? state->strike_reach : animation_reach;
				animation_set = state->is_attack_restricted ? _animation_melee_variant_2 : _animation_melee_variant_3;
				real extended_total_travel = 0.0f;
				short extended_duration_ticks;
				real extended_event_travel;
				short extended_event_ticks = 0;
				unit_index = actor->unit_index;
				if (unit_animation_get_timing(unit_index, _string_id_current, animation_set, &extended_event_ticks,
					&extended_event_travel, &extended_duration_ticks, &extended_total_travel))
				{
					// The extended strike gets its reach from the whole animation.
					// Prediction uses a fraction of the delay to the hit. A missing hit event leaves the delay at NONE
					// (minus one tick).
					state->extended_strike_delay_ticks = extended_event_ticks;
					state->extended_strike_reach = extended_total_travel;
				}
			}
			result = true;
		}
	}
	return result;
}
