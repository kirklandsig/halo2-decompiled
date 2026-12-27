// @flags /O2 /arch:SSE /Gr
/* Actors take cover (type 0x2b) at a level firing position or an object marker and lean out to shoot
   (0x2c). Vehicles move to a position at the right range from their target (0x54).
   An object marker gives a place and orientation for a cover pose. Area searches and swarms
   also use the target priority check here. For the search for cover, start at actor_behavior_cover_move,
   at the end. The actor's slot stores the state of the current behavior. Cover and peek
   pass that state back and forth when the actor changes pose. A prop reference links the actor to a known
   object. Its tracking record gives the time of the last sighting. */

#include "bit_vector.h"
#include "object_kinds.h"
#include "object_markers.h"
#include "object_tag_definitions.h"
#include "actor_behavior.h"
#include "actor_movement.h"
#include "actor_shared_records.h"
#include "unit_request_ticks.h"
#include "props.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "ai_dialogue_requests.h"
#include "unit_requests.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "vector_products.h"

#include "actor_behavior_take_cover.h"
#include "actor_behavior_cover_triggers.h"
#include "path_node_bindings.h"
#include "actor_state_and_controls.h"
#include "character_tag_accessors.h"
#include "actor_path_movement.h"
#include "actor_props.h"
#include "ai_joint_behaviors.h"
#include "dynamic_firing_points.h"
#include "actor_path_planning.h"
#include "actor_threat_assessment.h"
#include "ai_path_locations.h"
#include "vector_magnitudes.h"
#include "path_point_positions.h"
#include "object_attachment.h"
#include "vehicle_trick_start.h"
#include "ai.h"
#include "simulation_entity_create.h"
#include "object_transforms.h"
#include "unit_animation_control.h"
#include "actor_movement_goals.h"
#include "firing_position_search.h"

enum
{
	k_cover_on_foot_or_driver_mask = k_target_search_states,
	k_reposition_driver_mask = 0xbfc,
	k_peek_hit_minimum_seconds = 2,
	k_peek_hit_delay_choices = 3,
	_line_going_to_cover = 0x47,
	_firing_position_cover = 2,
	_firing_position_vehicle_reposition = 7,
	_vehicle_trick_none = 0,
	_vehicle_trick_roll_left = 1,
	_vehicle_trick_roll_right = 2,
	k_cover_object_capacity = 20,
	k_object_has_cover_flag = 4
};

#define k_peek_duration_scale_seconds 2.0f
#define k_exposure_grace_seconds 0.5f
#define k_cover_line_minimum_seconds 1.0f
#define k_cover_line_delay_span 2.0f
#define k_cover_line_maximum_seconds 3.0f
#define k_cover_facing_threshold 0.95f
#define k_fire_after_sighting_seconds 1.0f
#define k_perch_exposure_distance 2.0f
#define k_default_vehicle_range 20.0f
#define k_default_boost_distance 4.0f
#define k_boost_alignment 0.9f
#define k_vehicle_forward_score_weight 15.0f
#define k_extra_target_distance 10.0f
#define k_roll_target_alignment 0.9f
#define k_roll_destination_alignment 0.70710677f
#define k_roll_left_offset 1.0f
#define k_roll_right_offset -1.0f
#define k_cover_search_radius 4.0f
#define k_initial_cover_distance_squared k_real_max
#define k_cover_marker_upright_threshold 0.95f
#define k_cover_repeller_weight 10.0f
#define k_cover_repeller_radius 3.0f

struct s_vehicle_reposition_state
{
	bool has_destination;
	byte unknown01;
	short ticks_beyond_range;
	byte unknown04[k_slot_local_bytes - 4];
};
CHECK_SIZE(s_vehicle_reposition_state, 0x34);
CHECK_OFFSET(s_vehicle_reposition_state, ticks_beyond_range, 2);

struct s_vehicle_reposition_slot
{
	s_slot_header header;
	s_vehicle_reposition_state reposition;
};
CHECK_SIZE(s_vehicle_reposition_slot, sizeof(s_slot));
CHECK_OFFSET(s_vehicle_reposition_slot, reposition, offsetof(s_slot, local_variables));

#define UNIT_POSE(unit_index) UNIT_ACTIONS_GET((s_unit_record *)ai_object_get(unit_index))->pose_mode

/* Draws a duration between the two bounds, like random_real_between.
   The random value goes into a local first to match the original's code. */
static inline real random_range(real lower, real upper)
{
	real random = slot_random();

	return lower + (upper - lower) * random;
}

bool __stdcall actor_behavior_cover_move(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_vehicle_reposition_move(long actor_index, s_slot *slot);

// Adds the nearest whole number of ticks to the timer.
PRIVATE __forceinline void actor_cover_add_rounded_ticks(real ticks, short *timer)
{
	long rounded_ticks;
	__asm
	{
		fld ticks
		fistp rounded_ticks
	}
	*timer += (short)rounded_ticks;
}

// Sets the timer to the nearest whole number of ticks.
PRIVATE __forceinline void actor_cover_set_rounded_ticks(real ticks, short *timer)
{
	long rounded_ticks;
	__asm
	{
		fld ticks
		fistp rounded_ticks
	}
	*timer = (short)rounded_ticks;
}

// Peeking

// Starts a peek of two to four seconds and always returns true.
// The move callback asks the unit to lean out.
// @retail 0x1ac090
bool __stdcall actor_behavior_peek_start(long actor_index, s_slot *slot)
{
	s_actor_cover_state *state = &((s_cover_slot *)slot)->cover;

	actor_cover_set_rounded_ticks(g_game_time_globals->ticks_per_second *
		((random_next_real(&g_random_seeds->deterministic_seed, 0, 0) + 1.0f) * k_peek_duration_scale_seconds), &state->remaining_ticks);
	state->should_keep_pose = false;
	return true;
}

// Decides whether to keep peeking, return to cover or stop. A refused cover request ends the peek.
// A hit in a pose adds two to four seconds to the timer. If the unit accepts the cover request,
// it carries that timer into cover. Losing the pose starts cover afresh. If the peek expires
// instead, the unit leaves the pose and cannot choose cover again in this decision.
// @retail 0x1ac100
short __stdcall actor_behavior_peek_evaluate(long actor_index, s_slot *slot, s_slot *next)
{
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_actor_cover_state *state = &((s_cover_slot *)slot)->cover;
	long unit_index = actor->unit_index;
	short mode = UNIT_POSE(unit_index);
	if (mode != _unit_pose_none && actor->recent_shield_damage + actor->recent_body_damage > g_math_real_zero)
	{
		short delay_seconds = k_peek_hit_minimum_seconds +
			random_index(&g_random_seeds->deterministic_seed, k_peek_hit_delay_choices);
		actor_cover_add_rounded_ticks((real)delay_seconds * g_game_time_globals->ticks_per_second, &state->remaining_ticks);
		state->is_ready_to_leave = false;
		actor_cover_set_rounded_ticks(g_game_time_globals->ticks_per_second * k_exposure_grace_seconds, &state->exposure_grace_ticks);
		if (actor->prop_ref_index != NONE)
			actor_clear_recent_attacker_flags(actor_index);
		if (unit_request_by_type(actor->unit_index, _unit_request_take_cover))
		{
			g_actor_behavior_handler_table[_behavior_peek]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
			*next = *slot;
			state->should_keep_pose = true;
			result = _behavior_take_cover;
		}
		else
			result = g_actor_behavior_result_none;
	}
	else if (mode == _unit_pose_none)
		result = _behavior_take_cover;
	else if (state->remaining_ticks == 0)
	{
		unit_request_by_type(unit_index, _unit_request_exit_pose);
		g_actor_behavior_handler_table[_behavior_take_cover]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Ends the peek by asking the unit to leave its pose and giving up its claim to the object's firing positions.
// These positions move with the object and are called dynamic firing points.
// An accepted return to cover after a hit preserves both the pose and the claim.
// A unit waiting for its squad keeps its firing points even when it leaves the pose.
// @retail 0x1ac270
void __stdcall actor_behavior_peek_stop(long actor_index, s_slot *slot)
{
	s_actor_cover_state *state = &((s_cover_slot *)slot)->cover;

	if (!state->should_keep_pose)
	{
		s_actor_view *actor = actor_get(actor_index);
		long own_unit_index = actor->unit_index;
		s_unit_request request;
		memset(&request, 0, sizeof(request));
		request.type = _unit_request_exit_pose;
		unit_request_dispatch(own_unit_index, &request);
		if (!actor->is_awaiting_squad && actor->location_record_index != NONE)
			dynamic_firing_points_set_owner(actor_index);
	}
}

// Returns true if the unit already leans out or accepts a request to lean out from cover.
// Returns false in any other pose.
// @retail 0x1ac300
bool __stdcall actor_behavior_peek_move(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	long unit_index = actor->unit_index;

	switch (UNIT_POSE(actor->unit_index))
	{
	case _unit_pose_cover:
		result = unit_request_by_type(unit_index, _unit_request_peek_from_cover);
		break;
	case _unit_pose_peek:
		result = true;
		break;
	}
	return result;
}

// Counts down the peek without running past zero.
// @retail 0x1ac360
void __stdcall actor_behavior_peek_tick(long actor_index, s_slot *slot)
{
	s_actor_cover_state *state = &((s_cover_slot *)slot)->cover;

	if (state->remaining_ticks > 0)
		state->remaining_ticks--;
}

// Aims at the target. The actor requests fire only while the unit leans out of cover.
// @retail 0x1ac380
void __stdcall actor_behavior_peek_aim_from_cover(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	long unit_index = actor->unit_index;

	actor->aiming_mode = _actor_aim_to_fire;
	actor->aiming_direction_type = _actor_direction_target;
	if (UNIT_POSE(unit_index) == _unit_pose_peek)
		actor->wants_to_fire = true;
}

// Taking cover

// Gives taking cover high priority while the actor has a target, unless the actor is a swarm.
// @retail 0x1ac3f0
short __stdcall actor_behavior_cover_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE && !actor->is_swarm)
		result = k_actor_priority_high;
	return result;
}

// Starts or resumes cover and always returns true.
// A fresh start chooses the cover duration and delays the first call by one to three seconds.
// Returning after a hit keeps the remaining peek time plus the hit delay. Losing the pose starts fresh.
// @retail 0x1ac430
bool __stdcall actor_behavior_cover_start(long actor_index, s_slot *slot)
{
	s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);
	s_actor_cover_state *state = &((s_cover_slot *)slot)->cover;
	bool *keep_pose = &state->should_keep_pose;

	if (!state->is_initialized)
	{
		real delay = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
			character->minimum_seconds, character->maximum_seconds);
		real random = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
		real line_delay = k_cover_line_minimum_seconds + k_cover_line_delay_span * random;

		state->needs_position = true;
		state->is_ready_to_leave = false;
		state->is_in_cover = false;
		state->has_pose = false;
		state->was_pose_accepted = false;
		state->is_initialized = true;
		state->exposure_grace_ticks = 0;
		state->has_requested_reload = false;
		state->dialogue_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * line_delay);
		state->has_facing = false;
		actor_reset_movement_goal(actor_index);
		if (g_math_real_zero > delay)
		{
			// Indefinite cover leaves remaining_ticks untouched, as in the original.
			state->waits_indefinitely = true;
		}
		else
		{
			state->remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * delay);
			state->waits_indefinitely = false;
		}
	}
	*keep_pose = false;
	return true;
}

// Decides whether to stay in cover, switch to a peek or stop.
// An actor ready to leave can keep its cover pose for a peek if it has no invitation
// to regroup and the current decision allows peeking. Otherwise it gives up the pose.
// @retail 0x1ac570
short __stdcall actor_behavior_cover_evaluate(long actor_index, s_slot *slot, s_slot *next)
{
	short result = g_actor_behavior_result_continue;
	s_cover_slot *current = (s_cover_slot *)slot;

	if (current->cover.is_ready_to_leave)
	{
		g_actor_behavior_handler_table[_behavior_take_cover]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
		if (!actor_has_joint_invitation(actor_index, _behavior_cover_regroup) &&
			current->cover.is_in_cover && current->cover.has_pose &&
			g_actor_behavior_handler_table[_behavior_peek]->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
			(g_actor_behavior_handler_table[_behavior_peek]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
			TEST_FIELD_BIT(SLOT_TYPE_BITS->can_peek))
		{
			*next = *slot;
			current->cover.should_keep_pose = true;
			result = _behavior_peek;
		}
		else
		{
			current->cover.should_keep_pose = false;
			result = g_actor_behavior_result_none;
		}
	}
	return result;
}

// Updates the call timer and decides when the actor is ready to leave cover.
// The actor can call out on the way there. In cover it can leave to pursue aggressively
// or when its time is up and its shield reaches the character's threshold.
// An unreachable target or an unlimited wait prevents either departure.
// Without a target the actor is always ready to leave.
// @retail 0x1acfd0
void __stdcall actor_behavior_cover_tick(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);
	s_actor_cover_state *state = &((s_cover_slot *)slot_state_get(slot))->cover;

	if (actor->prop_ref_index == NONE)
	{
		state->is_ready_to_leave = true;
	}
	else
	{
		s_prop_node_view *prop = prop_node_get(actor->prop_ref_index);

		if (state->exposure_grace_ticks > 0)
			state->exposure_grace_ticks--;
		if (state->is_in_cover)
		{
			real line_delay = random_range(k_cover_line_minimum_seconds, k_cover_line_maximum_seconds);

			if (state->waits_indefinitely)
			{
				state->is_ready_to_leave = false;
			}
			else
			{
				short remaining = --state->remaining_ticks;

				if (prop_is_marked_unreachable(actor->prop_ref_index))
					state->is_ready_to_leave = false;
				else
					state->is_ready_to_leave = actor->is_pursuing_aggressively ||
						actor->shield_vitality >= character->exit_shield_threshold && remaining <= 0;
			}
			state->dialogue_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * line_delay);
		}
		else if (state->dialogue_delay_ticks > 0 && --state->dialogue_delay_ticks == 0)
		{
			ai_dialogue_request_actor_line(_line_going_to_cover, actor_index, NULL, prop->object_index, NONE);
		}
	}
}

// Controls aim and asks for a cover pose on arrival once the unit faces within about 18 degrees
// of the cover direction. Without a pose the actor crouches there.
// When tracking a target, the actor gives the cover direction priority on arrival if the pose
// specifies a facing. Otherwise it requests fire at a visible target or one seen less than a
// second ago, even after arrival. Failing that, it aims toward the target or along the cover.
// @retail 0x1ad130
void __stdcall actor_behavior_cover_face_and_take(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_cover_state *state = &((s_cover_slot *)slot)->cover;

	// Wait for the actor to face the cover before asking the unit for a pose.
	if (actor_get(actor_index)->route_status == k_route_arrived)
	{
		if (state->has_pose)
		{
			if (state->has_facing && dot3f(&actor->forward, &state->facing) > k_cover_facing_threshold)
			{
				short mode = UNIT_POSE(actor->unit_index);
				if (mode == _unit_pose_none || mode == _unit_pose_peek)
				{
					s_unit_request request;
					request.type = _unit_request_take_cover;
					path_point_get_world_position(&state->point, &request.cover_pose.point);
					/* Copied through a union to match the original's code. */
					union s_cover_facing_components
					{
						dword components[k_real_axis_count];
						vector3f look_direction;
					};
					s_cover_facing_components facing_bits;
					facing_bits.look_direction = state->facing;
					dword facing_i = facing_bits.components[0];
					dword facing_j = facing_bits.components[1];
					dword facing_k = facing_bits.components[2];
					*(dword *)&request.cover_pose.facing.i = facing_i;
					request.cover_pose.cover_mode = state->pose_type;
					*(dword *)&request.cover_pose.facing.j = facing_j;
					*(dword *)&request.cover_pose.facing.k = facing_k;
					if (unit_request_dispatch(actor->unit_index, &request))
					{
						state->exposure_grace_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_exposure_grace_seconds);
						state->was_pose_accepted = true;
					}
					else
						state->has_pose = false;
				}
			}
		}
		else
			actor->should_crouch_at_rest = true;
	}

	// Without a tracking view the actor can still aim at the target.
	if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);
		actor->wants_weapon_raised = true;
		if (view)
		{
			if (actor_get(actor_index)->route_status == k_route_arrived && state->has_facing && state->has_pose)
			{
				actor->aiming_mode = _actor_aim_while_moving;
				actor->aiming_direction_type = _actor_direction_vector;
				actor->aiming_target.vector = state->facing;
				actor->requests_precise_facing = true;
			}
			else if (node->visual_detection_level >= _detection_faint ||
				k_fire_after_sighting_seconds >
					(g_game_time_globals->game_time - view->last_seen_time) * g_game_time_globals->seconds_per_tick)
			{
				actor->wants_to_fire = true;
				actor->aiming_mode = _actor_aim_to_fire;
				actor->aiming_direction_type = _actor_direction_target;
			}
			else if (!view->is_last_position_checked && view->last_position_visibility <= _perception_full)
			{
				actor->aiming_mode = _actor_aim_while_moving;
				actor->aiming_direction_type = _actor_direction_target;
			}
			else if (actor_has_arrived(actor_index) && state->has_facing)
			{
				actor->aiming_mode = _actor_aim_while_moving;
				actor->aiming_direction_type = _actor_direction_vector;
				actor->aiming_target.vector = state->facing;
			}
			else
			{
				actor->aiming_mode = _actor_aim_requested;
				actor->aiming_direction_type = _actor_direction_target;
			}
		}
		else
		{
			actor->aiming_mode = _actor_aim_requested;
			actor->aiming_direction_type = _actor_direction_target;
		}
		if (actor->is_flying)
			actor->can_flight_boost = true;
	}
}

// Returns true if the actor is exposed in cover. A recent hit from a tracked enemy counts as exposure.
// At lower threat levels, a perched unit is exposed if the target is less than two units away.
// Other units are exposed if the target is visible.
// @retail 0x1acd30
bool actor_cover_is_exposed(long actor_index, s_prop_node_view *prop)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor->threat_level >= _threat_recent_hit)
	{
		result = true;
	}
	else if (UNIT_POSE(actor->unit_index) == _unit_pose_perch)
	{
		if (k_perch_exposure_distance > prop->distance)
			result = true;
	}
	else if (prop->visual_detection_level >= _detection_faint)
	{
		result = true;
	}
	return result;
}

// Records when cover ends. Unless a peek follows, the unit leaves its cover or peek pose and
// releases its dynamic firing points if it is not waiting for its squad.
// @retail 0x1ad400
void __stdcall actor_behavior_cover_stop(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_cover_state *state = &((s_cover_slot *)slot)->cover;

	actor->times[k_cover_pressure_timer] = g_game_time_globals->game_time;
	long unit_index = actor->unit_index;
	short mode = UNIT_POSE(unit_index);
	if (!state->should_keep_pose)
	{
		if (mode == _unit_pose_cover || mode == _unit_pose_peek)
			unit_request_by_type(unit_index, _unit_request_exit_pose);
		if (!actor->is_awaiting_squad && actor->location_record_index != NONE)
			dynamic_firing_points_set_owner(actor_index);
	}
}

// Drops the chosen cover pose when the stored locations in the level are cleared.
// @retail 0x1ad4a0
void __stdcall actor_behavior_cover_forget_pose(long actor_index, s_slot *slot)
{
	s_actor_cover_state *state = &((s_cover_slot *)slot)->cover;

	if (state->has_pose)
		state->has_pose = false;
}

// Vehicle repositioning

// Tells whether the target is beyond the range that the character prefers in this vehicle, 20 units by
// default. Without settings for the vehicle it never is.
// @retail 0x1ad4c0
bool actor_vehicle_target_is_distant(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index,
		ai_object_get(actor->vehicle_index)->definition_index);

	if (settings)
	{
		s_prop_node_view *prop = prop_node_get(prop_ref_index);
		real range = settings->preferred_range > g_math_real_zero ? settings->preferred_range : k_default_vehicle_range;
		result = prop->distance > range;
	}
	return result;
}

// Gives high priority while the actor has a target. Area searches, vehicle repositioning and swarm attacks share it.
// @retail 0x1ad550
short __stdcall actor_behavior_target_priority(long actor_index)
{
	short result = k_actor_priority_none;

	if (actor_get(actor_index)->prop_ref_index != NONE)
		result = k_actor_priority_high;
	return result;
}

// Starts vehicle repositioning and always returns true. The move callback chooses the destination.
// Clears the old destination and resets the timer that measures how long the target stays beyond the preferred range.
// @retail 0x1ad590
bool __stdcall actor_behavior_vehicle_reposition_start(long actor_index, s_slot *slot)
{
	s_vehicle_reposition_state *state = &((s_vehicle_reposition_slot *)slot)->reposition;

	state->has_destination = false;
	state->ticks_beyond_range = 0;
	return true;
}

// Returns to combat on arrival or once the target stays beyond the preferred range
// longer than allowed. Losing the vehicle, the target or the vehicle settings ends repositioning.
// @retail 0x1ad5b0
short __stdcall actor_behavior_vehicle_reposition_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->vehicle_index != NONE)
	{
		s_vehicle_reposition_state *state = &((s_vehicle_reposition_slot *)slot)->reposition;
		s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index,
			ai_object_get(actor->vehicle_index)->definition_index);
		if (actor->prop_ref_index != NONE && settings)
		{
			result = g_actor_behavior_result_continue;
			if (actor_vehicle_target_is_distant(actor_index, actor->prop_ref_index))
				state->ticks_beyond_range++;
			else
				state->ticks_beyond_range = 0;
			if (state->has_destination && actor_has_arrived(actor_index) ||
				(real)state->ticks_beyond_range * g_game_time_globals->seconds_per_tick > settings->distance_grace_time)
			{
				result = _behavior_combat;
			}
		}
	}
	return result;
}

// Aims at the target and requests fire.
// Requests a boost if the next point on the route lies almost straight ahead and farther away
// than the minimum boost distance, 4 units by default.
// @retail 0x1ada70
void __stdcall actor_behavior_vehicle_reposition_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = _actor_aim_requested;
	actor->aiming_direction_type = _actor_direction_target;
	actor->wants_to_fire = true;
	if (((s_vehicle_reposition_slot *)slot)->reposition.has_destination)
	{
		char index = actor->path_index;

		if (index < actor->path_count)
		{
			s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index,
				ai_object_get(actor->vehicle_index)->definition_index);
			real distance = k_default_boost_distance;
			s_actor_point_entry *entry = &actor->path_entries[index];
			vector3f direction;

			if (settings->minimum_boost_distance > 0.0f)
				distance = settings->minimum_boost_distance;
			actor_update_path_location(actor_index);
			path_point_vector_between(&actor->path_location.point, &entry->point, &direction);
			if (vector3f_normalize_get_length(&direction) > distance && dot3f(&actor->forward, &direction) > k_boost_alignment)
				actor_set_boost(actor_index, true);
		}
	}
}

// Behavior handlers

// Alert states 2 to 9, on foot or driving. Taking cover and peeking share this mask.
long g_actor_behavior_cover_mask = k_cover_on_foot_or_driver_mask;

// The chooser passes a writable slot through evaluate_argument. Cover and peek copy their
// state there when switching between the two behaviors.
s_slot_action_handler g_actor_behavior_peek =
{
	{
		_behavior_peek, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		0, (t_slot_evaluate)actor_behavior_peek_evaluate, actor_behavior_peek_start, actor_behavior_peek_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_peek_move, actor_behavior_peek_tick, actor_behavior_peek_aim_from_cover
};
static c_slot_mask_initializer actor_peek_initialize_mask(g_actor_behavior_peek.head.mask, g_actor_behavior_cover_mask);

s_slot_action_handler g_actor_behavior_cover =
{
	{
		_behavior_take_cover, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_cover_priority, (t_slot_evaluate)actor_behavior_cover_evaluate, actor_behavior_cover_start, actor_behavior_cover_stop, NONE, {0},
		0, 0, 0, actor_behavior_cover_forget_pose, 0, 0, 0
	},
	actor_behavior_cover_move, actor_behavior_cover_tick, actor_behavior_cover_face_and_take
};
static c_slot_mask_initializer actor_take_cover_initialize_mask(g_actor_behavior_cover.head.mask, g_actor_behavior_cover_mask);

// Alert states 2 to 9, driving.
long g_actor_behavior_vehicle_reposition_mask = k_reposition_driver_mask;

s_slot_action_handler g_actor_behavior_vehicle_reposition =
{
	{
		_behavior_vehicle_reposition, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_target_priority, actor_behavior_vehicle_reposition_evaluate, actor_behavior_vehicle_reposition_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_vehicle_reposition_move, 0, actor_behavior_vehicle_reposition_control
};
static c_slot_mask_initializer actor_vehicle_reposition_initialize_mask(g_actor_behavior_vehicle_reposition.head.mask,
	g_actor_behavior_vehicle_reposition_mask);

// Returns true if the actor cannot update its path yet, is still following its route
// or adopts a new firing position.
// The search favors positions beyond the preferred range from the target.
// A new search fails without vehicle settings or if the actor cannot adopt a position.
// In forward flight the vehicle can roll toward its first destination while facing a flying target.
// @retail 0x1ad6a0
bool __stdcall actor_behavior_vehicle_reposition_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;
	s_vehicle_reposition_state *slot_state = &((s_vehicle_reposition_slot *)slot)->reposition;
	if (actor->can_update_path)
	{
		// Keep following an existing route until it ends.
		if (slot_state->has_destination && actor_is_following_path(actor_index))
			goto done;
		s_character_vehicle_entry *vehicle_settings = actor_get_character_vehicle_entry(actor_index,
			ai_object_get(actor->vehicle_index)->definition_index);
		if (vehicle_settings)
		{
			// Score forward positions that leave enough room to engage the target.
			byte *scratch = ai_scratch_buffer_get();
			s_firing_position_candidate_view candidate;
			bool path_found;
			s_reference reference;
			{
				long previous_owner_index;
				s_firing_position_request request;
				memset(&request, 0, sizeof(request));
				request.forward_score_weight = k_vehicle_forward_score_weight;
				request.type = _firing_position_vehicle_reposition;
				request.allows_random_fallback = true;
				request.prefers_forward_positions = true;
				real wanted_range = vehicle_settings->preferred_range > 0.0f ? vehicle_settings->preferred_range : k_default_vehicle_range;
				request.minimum_travel_distance = wanted_range * 0.5f;
				request.minimum_target_distance = wanted_range;
				request.preferred_target_distance = wanted_range + k_extra_target_distance;
				reference = actor_find_firing_position(actor_index, &request, &candidate,
					&previous_owner_index, scratch, &path_found);
				reference = actor_adopt_firing_position(actor_index, reference, previous_owner_index, scratch, path_found, true);
			}
			s_reference no_position = g_firing_position_none;
			if (REFERENCE_EQUAL(reference, no_position))
			{
				result = false;
				actor_get(actor_index)->can_update_path = result;
			}
			else
			{
				// Only the first destination can prompt a roll toward the new route.
				if (!slot_state->has_destination && actor->steering_mode == _actor_steer_forward_flight && actor->prop_ref_index != NONE)
				{
					s_prop_node_view *target = prop_node_get(actor->prop_ref_index);
					// The full observation also records whether the target flies.
					s_actor_object_observation *target_state = (s_actor_object_observation *)prop_node_state(target);
					if (target->state >= _prop_perceived && target->state <= _prop_just_lost && target_state->is_flying)
					{
						long own_vehicle_index = actor->vehicle_index;
						vector3f vehicle_forward;
						vector3f vehicle_up;
						object_get_facing_in_world(own_vehicle_index, &vehicle_forward, &vehicle_up);
						vector3f target_direction;
						vector3d_from_points3d(&actor->position, &target_state->position, &target_direction);
						vector3f_normalize_get_length(&target_direction);
						real alignment = dot3f(&vehicle_forward, &target_direction);

						// Check the target and destination against the vehicle heading.
						if (alignment > k_roll_target_alignment)
						{
							vector3f destination_direction;
							vector3d_from_points3d(&actor->position, &candidate.position, &destination_direction);
							real destination_distance = vector3f_normalize_get_length(&destination_direction);
							alignment = dot3f(&vehicle_forward, &destination_direction);
							if (alignment > k_roll_destination_alignment)
							{
								// Choose the roll from the lateral distance to the destination.
								vector3f side;
								cross3f(&vehicle_up, &vehicle_forward, &side);
								real side_offset = dot3f(&side, &destination_direction);
								side_offset *= destination_distance;
								long trick = _vehicle_trick_none;
								if (side_offset > k_roll_left_offset)
									trick = _vehicle_trick_roll_left;
								else if (k_roll_right_offset > side_offset)
									trick = _vehicle_trick_roll_right;
								if (trick)
									vehicle_start_trick(own_vehicle_index, trick);
							}
						}
					}
				}
				slot_state->has_destination = true;
			}
			ai_scratch_buffer_release(scratch);
		}
		else
			result = false;
	}
done:
	return result;
}

// Finds nearby object cover and returns true if the actor attaches to its firing points.
// Searches within four units and considers the first 20 objects found. Collects up to 32 markers
// and their types from the nearest eligible object. An upright marker facing away from
// target_position allows attachment even if no marker projects onto a path.
// Failure clears the cover owner. An actor without a unit skips the search,
// clears any old cover owner and returns false.
// @retail 0x1ac610
bool __stdcall actor_collect_object_cover_positions(long actor_index, point3f const *target_position,
	s_object_marker *markers, short *marker_types)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (actor->unit_index != NONE)
	{
		// The search starts in the unit's cluster. unit->leaf_bits identifies the region of space,
		// and unit->cluster_and_bsp_bits packs the cluster and level section into one word.
		s_object_common_datum *unit = OBJECT_DATUM_AT(actor->unit_index);
		dword unit_location[2];
		// Both location words are read by byte offset to match the original's code.
		unit_location[0] = *(dword *)((byte *)unit + (long)offsetof(s_object_common_datum, leaf_bits));
		unit_location[1] = *(dword *)((byte *)unit + (long)offsetof(s_object_common_datum, cluster_and_bsp_bits));
		point3f unit_position;
		object_get_world_position(actor->unit_index, &unit_position);
		long object_indices[k_cover_object_capacity];
		short object_count = objects_search_by_radius(k_search_collidable_objects_flag,
			k_object_units_scenery_machines_crates_mask, unit_location, &unit_position, k_cover_search_radius,
			object_indices, k_cover_object_capacity);
		if (object_count > 0)
		{
			// Distance to cover is measured between the centers of the bounding spheres.
			long closest_object_index = NONE;
			real closest_distance_squared = k_initial_cover_distance_squared;
			for (short list_index = 0; list_index < object_count; ++list_index)
			{
				long object_index = object_indices[list_index];
				if (object_index != actor->unit_index)
				{
					s_ai_object *object = ai_object_get(object_index);
					s_object_definition *object_definition =
						(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
					if (object_definition->ai_properties.count > 0 &&
						(((s_object_ai_properties *)object_definition->ai_properties.address)->flags_low & k_object_has_cover_flag) &&
						dynamic_firing_points_can_attach(actor_index, object_index, false))
					{
						vector3f offset;
						offset.i = object->bounds_center.x - unit->bounds_center.x;
						offset.j = object->bounds_center.y - unit->bounds_center.y;
						offset.k = object->bounds_center.z - unit->bounds_center.z;
						real distance_squared = offset.k * offset.k;
						distance_squared += offset.j * offset.j;
						distance_squared += offset.i * offset.i;
						if (closest_distance_squared > distance_squared)
						{
							closest_distance_squared = distance_squared;
							closest_object_index = object_index;
						}
					}
				}
			}

			// Only the closest object contributes markers.
			if (closest_object_index != NONE)
			{
				short marker_count = dynamic_firing_points_collect_markers(closest_object_index,
					markers, marker_types, k_dynamic_firing_point_limit);
				if (marker_count > 0 && g_loaded_level_section->pathfinding_count > 0 &&
					g_loaded_level_section->pathfinding)
				{
					long record_index = NONE;
					s_dynamic_firing_set *record = NULL;
					for (short marker_index = 0; marker_index < marker_count; ++marker_index)
					{
						s_object_marker *marker = &markers[marker_index];
						vector3f target_offset;
						target_offset.i = target_position->x - marker->matrix.position.x;
						target_offset.j = target_position->y - marker->matrix.position.y;
						target_offset.k = target_position->z - marker->matrix.position.z;

						// The marker's forward axis must point up. Its up axis points away from the target.
						if (dot3f(g_real_math_up3d, &marker->matrix.forward) > k_cover_marker_upright_threshold)
						{
							vector3f const *marker_direction = &marker->matrix.up;
							real target_alignment = marker_direction->k * target_offset.k;
							target_alignment += marker_direction->j * target_offset.j;
							target_alignment += marker_direction->i * target_offset.i;
							if (0.0f > target_alignment)
							{
								// The first qualifying marker triggers attachment.
								if (record_index == NONE)
								{
									record_index = dynamic_firing_points_find(closest_object_index, _dynamic_firing_set_cover);
									if (record_index == NONE)
										record_index = dynamic_firing_points_create_cover(closest_object_index);
									if (record_index == NONE)
										break;
									dynamic_firing_points_set_owner(actor_index, closest_object_index);
									dynamic_firing_points_attach_actor(record_index, actor_index);
									record = (s_dynamic_firing_set *)g_ai_dynamic_firing_points->data + (record_index & k_record_pool_index_mask);
									result = true;
								}

								// Only markers without a firing position need projection.
								if (record_index != NONE &&
									!(record->active[marker_index >> (long)k_bit_vector_dword_shift] &
										(1UL << (marker_index & (long)k_bit_vector_dword_mask))))
								{
									s_path_node_position path_point;
									long sector_index;
									if (dynamic_firing_points_project_marker(record_index, marker,
										marker_types[marker_index], NULL, &path_point, &sector_index) &&
										sector_index != NONE && sector_index != k_invalid_sector_index)
										dynamic_firing_points_add_marker(record_index, &path_point, marker_index,
											marker_types[marker_index], sector_index, marker_direction);
								}
							}
						}
					}
				}
			}
		}
	}

	// A failed search releases the old set.
	if (!result)
	{
		actor = actor_get(actor_index);
		if (actor->location_record_owner_index != NONE)
		{
			if (actor->location_record_index != NONE)
				dynamic_firing_points_detach_actor(actor_index);
			actor->location_record_owner_index = NONE;
			actor->location_record_failed_update_ticks = 0;
		}
	}
	return result;
}

// Returns true if the actor sets a goal for the cover pose or adopts the firing position itself.
// A pose with no path to it fails the move. Without a pose, the actor tries to claim the position.
// If the claim succeeds, it uses the last stretch of the path to face back toward its approach.
// @retail 0x1ac9e0
bool actor_move_to_cover_position(long actor_index, s_reference reference, s_firing_position_candidate_view const *candidate,
	byte *scratch, bool path_found, long previous_owner_index, s_object_marker const *markers, s_actor_cover_state *destination)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	bool pose_available = false;
	destination->has_facing = false;
	s_firing_position_definition_view *firing_position = firing_position_resolve_reference(reference);

	// Try to reach the pose associated with the selected side of cover.
	if (candidate->cover_side != 0 &&
		firing_position->sector_index != NONE &&
		firing_position->sector_index != k_invalid_sector_index)
	{
		result = actor_set_cover_pose_goal(candidate, actor_index, reference,
			markers, false, &destination->point, &destination->facing, &destination->signed_pose_type, &pose_available);
		if (result)
		{
			destination->has_pose = true;
			destination->was_pose_accepted = false;
			destination->has_facing = true;
			destination->needs_position = false;
			goto done;
		}
		if (pose_available)
			goto done;
	}
	{
		// Without a usable pose, claim the firing position itself.
		s_reference adopted_reference = actor_adopt_firing_position(actor_index, reference,
			previous_owner_index, scratch, path_found, true);
		destination->needs_position = false;
		s_reference no_position = g_firing_position_none;
		if (REFERENCE_EQUAL(adopted_reference, no_position))
		{
			actor_get(actor_index)->can_update_path = false;
			result = false;
			goto done;
		}
		destination->has_pose = false;
		result = true;

		// Face back along the final segment of the approach.
		if (actor->path_count > 0)
		{
			actor_update_path_location(actor_index);
			s_path_node_position const *path_end = &actor->path_entries[actor->path_count - 1].point;
			s_path_node_position const *previous_point;
			if (actor->path_count > 1)
				previous_point = &actor->path_entries[actor->path_count - 2].point;
			else
				previous_point = &actor->path_location.point;
			if (path_end && previous_point)
			{
				path_point_vector_between(path_end, previous_point, &destination->facing);
				destination->facing.k = 0.0f;
				destination->has_facing = vector3f_normalize_get_length(&destination->facing) > g_math_real_zero;
			}
		}
	}
done:
	return result;
}

// Once the object markers have been projected, the search can overwrite their types
// with the winning candidate; they share a union to match the original's stack.
// The markers themselves are still needed for the pose.
union s_cover_search_workspace
{
	short marker_types[k_dynamic_firing_point_limit];
	s_firing_position_candidate_view candidate;
};

// Searches for cover and returns true if the actor sets a goal for a pose or adopts a firing position.
// The search can include markers on a nearby object.
// A peeking unit keeps its pose and skips the history update. Otherwise the unit leaves its cover
// pose if it has one. Before the search, the actor remembers the firing position it already claims,
// if any.
// @retail 0x1acb50
bool __stdcall actor_find_and_enter_cover(long actor_index, s_actor_cover_state *state)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	// The observation lookup takes the full target reference behind the list node.
	s_actor_object_observation *target_state = prop_state_get_from_ref((s_prop_datum *)prop_node_get(actor->prop_ref_index));
	bool has_object_markers = false;
	state->is_in_cover = false;
	state->has_pose = false;
	long own_unit_index = actor->unit_index;
	short pose_mode = UNIT_POSE(own_unit_index);
	// A peeking actor keeps its pose and skips the history update.
	if (pose_mode != _unit_pose_peek)
	{
		if (pose_mode == _unit_pose_cover)
			unit_request_by_type(own_unit_index, _unit_request_exit_pose);
		if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
			actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
	}
	s_object_marker markers[k_dynamic_firing_point_limit];
	s_cover_search_workspace workspace;
	// Actors waiting for their squad skip cover on nearby objects.
	if (!actor->is_awaiting_squad)
		has_object_markers = actor_collect_object_cover_positions(actor_index,
			&target_state->position, markers, workspace.marker_types);

	// Favor approaches that stay clear of the target.
	s_firing_position_request request;
	memset(&request, 0, sizeof(request));
	request.type = _firing_position_cover;
	request.uses_target_repeller = true;
	request.repeller_weight = k_cover_repeller_weight;
	request.repeller_radius = k_cover_repeller_radius;
	request.allows_random_fallback = true;
	request.allows_perches = true;
	s_object_marker *cover_markers = has_object_markers ? markers : NULL;
	request.cover_markers = cover_markers;
	byte *scratch = ai_scratch_buffer_get();

	long previous_owner_index;
	bool path_found;
	s_reference reference = actor_find_firing_position(actor_index, &request, &workspace.candidate,
		&previous_owner_index, scratch, &path_found);
	s_reference no_position = g_firing_position_none;
	// An empty search ends path updates for this tick.
	if (REFERENCE_EQUAL(reference, no_position))
	{
		result = false;
		actor_get(actor_index)->can_update_path = result;
	}
	else
		result = actor_move_to_cover_position(actor_index, reference, &workspace.candidate,
			scratch, path_found, previous_owner_index, cover_markers, state);
	ai_scratch_buffer_release(scratch);
	return result;
}

// Manages the move into cover and returns true while the behavior can continue.
// A swarm, an actor ready to leave or a failed search returns false.
// The actor seeks new cover if it lacks a position or is exposed. An unsuitable position
// on the way triggers another search on the next path update. On taking cover the actor
// requests a call if it has a target and requests a reload only the first time.
// @retail 0x1acda0
bool __stdcall actor_behavior_cover_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	// The cover state is s_cover_slot::cover, immediately after the slot header.
	// Read through a volatile pointer to match the original's code.
	s_actor_cover_state *state = (s_actor_cover_state *)((byte *)*(s_slot *volatile *)&slot + (long)offsetof(s_cover_slot, cover));
	volatile bool result = true;
	if (actor->is_swarm)
		return false;
	if (state->is_ready_to_leave)
	{
		result = false;
		return result;
	}

	// Clear the recent attacker flags during the grace period and on arrival.
	// The exposure check still uses the actor's recorded threat level.
	s_prop_node_view *node = NULL;
	if (actor->prop_ref_index != NONE)
		node = prop_node_get(actor->prop_ref_index);
	if (state->exposure_grace_ticks > 0 || !state->needs_position && actor_has_arrived(actor_index) && !state->is_in_cover)
		actor_clear_recent_attacker_flags(actor_index);
	long unit_index;

	// Request another search if the claim is lost or the position is exposed.
	if (REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) ||
		state->is_in_cover && node && state->exposure_grace_ticks == 0 &&
		(unit_index = actor->unit_index, !unit_animation_blocks_new_action(unit_index)) && actor_cover_is_exposed(actor_index, node))
	{
		state->needs_position = true;
		state->is_in_cover = false;
	}

	// If the actor needs a pose, wait until the unit accepts it and its animation allows another action
	// before announcing arrival and reloading.
	if (!state->needs_position)
	{
		bool has_arrived = actor_get(actor_index)->route_status == k_route_arrived;
		if (has_arrived)
		{
			if (!state->is_in_cover &&
				(!state->has_pose || state->was_pose_accepted &&
					(unit_index = actor->unit_index, !unit_animation_blocks_new_action(unit_index))))
			{
				if (node)
					ai_dialogue_request_actor_line(_dialogue_reached_cover, actor_index, NULL, node->object_index, NONE);
				if (!state->has_requested_reload)
				{
					unit_request_by_type(actor->unit_index, _unit_request_reload_0);
					state->has_requested_reload = true;
				}
				state->is_in_cover = true;
			}
		}
		else
			state->is_in_cover = has_arrived;
	}

	// Run the pending search or recheck the destination along the way.
	if (actor->can_update_path)
	{
		if (state->needs_position)
		{
			bool found_cover = actor_find_and_enter_cover(actor_index, state);
			result = found_cover;
			return found_cover;
		}
		if (actor_is_following_path(actor_index) && !REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
		{
			s_firing_position_request request;
			memset(&request, 0, sizeof(request));
			request.type = _firing_position_cover;
			request.uses_target_repeller = true;
			request.repeller_weight = k_cover_repeller_weight;
			request.repeller_radius = k_cover_repeller_radius;
			request.allows_random_fallback = true;
			request.allows_perches = 1;
			if (!firing_position_is_suitable(actor_index, actor->claimed_firing_position, (s_firing_position_search *)&request))
				state->needs_position = true;
		}
	}
	return result;
}
