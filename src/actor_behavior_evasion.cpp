// @flags /O2 /arch:SSE /Gr
/* How an actor avoids a hazard on foot or as a driver, dives, or evades a target to the side. Start at
   actor_behavior_avoid_threat_priority for hazards and actor_behavior_evade_trigger for a sideways evade.
   The dive's trigger is in actor_behavior_dive_trigger.cpp and calls actor_try_dive_animation here. The driver's
   steering is in actor_driver_evasion_control.cpp. */

#include "base_definitions.h"
#include "actor_behavior.h"
#include "actor_movement.h"
#include "actor_threat_assessment.h"
#include "props.h"
#include "path_sector_traces.h"
#include "object_tag_definitions.h"
#include "object_script_values.h"
#include "ai_dialogue_requests.h"
#include "ai_actor.h"
#include "firing_position_ownership.h"
#include "actor_shared_records.h"
#include "vector_magnitudes.h"

#include "actor_behavior_evasion.h"
#include "path_node_bindings.h"
#include "actor_behavior_dive_trigger.h"
#include "actor_driver_evasion_control.h"
#include "quaternion_and_segment_math.h"
#include "random_fraction.h"
#include "actor_props.h"
#include "view_projection_and_weather.h"
#include "character_tag_accessors.h"
#include "actor_path_maneuvers.h"
#include "actor_unit_availability.h"
#include "ai.h"

enum
{
	_evade_timer = 10, /* index in s_actor_view::times */
	_dialogue_evade = 0x25,
	_dialogue_driver_evasion = 0x26,
	_animation_evade_left = 0x0a00002d,
	_animation_evade_right = 0x0b00002e,
	_animation_dive_left = 0x09000012,
	_animation_dive_right = 0x0a000013,
	_animation_dive_forward = 0x0a000010,
	_animation_dive_back = 0x09000011,
	k_dive_axis_count = 4
};

#define k_hazard_departure_speed 0.1f
#define k_path_direction_scale 3.0f
#define k_driver_extra_clearance 0.5f
#define k_driver_clear_seconds 1.0f
#define k_evade_minimum_alignment 0.4f
#define k_dive_score_bias 1.5f
#define k_dive_score_floor -0.5f

CHECK_OFFSET(s_unit_definition, unit.distance_of_evade_anim, 0x120);

/* What the driver's evasion remembers from tick to tick. */
struct s_driver_evasion_slot
{
	s_slot_header header;
	short clear_ticks; /* Ticks in a row without danger to the driver or the route just ahead. */
	byte unknown0e[sizeof(s_slot) - 0xe];
};

CHECK_SIZE(s_driver_evasion_slot, 0x40);

/* Return the length of a vector. The pragma and the copies are written this way to match the original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline real vector3f_length(vector3f const *vector)
{
	real z = vector->k;
	real y = vector->j;
	real x = vector->i;
	return (real)sqrt(x * x + y * y + z * z);
}
#pragma optimize("", on)

// Tests whether the hazard's predicted path threatens the actor's destination, the actor itself or the stretch of its
// route just ahead. Writes one answer for each. Any output can be NULL. Only the actor gets extra clearance.
// Without a route the destination takes the actor's result.
// @retail 0x1a8fa0
void actor_check_threat_path(long actor_index, real extra_clearance, bool *threatens_destination_out,
	bool *threatens_actor_out, bool *crosses_route_out)
{
	s_ai_object *hazard = ai_object_get(actor_get(actor_index)->hazard_object_index);
	s_actor_view *actor = actor_get(actor_index);
	bool crosses_route = false;
	bool threatens_destination;
	bool threatens_actor;
	bool moving_away = false;

	// A fast enough outward component rules out all three threats.
	real speed = vector3f_length(&hazard->velocity);

	if (speed > k_hazard_departure_speed)
	{
		vector3f direction;
		direction.i = actor->hazard_position.x - actor->position.x;
		direction.j = actor->hazard_position.y - actor->position.y;
		direction.k = actor->hazard_position.z - actor->position.z;
		vector3f_normalize_get_length(&direction);
		if (hazard->velocity.k * direction.k + hazard->velocity.j * direction.j +
			hazard->velocity.i * direction.i > k_hazard_departure_speed)
		{
			moving_away = true;
		}
	}
	if (moving_away)
	{
		threatens_destination = false;
		threatens_actor = false;
		crosses_route = false;
	}
	else
	{
		// Sweep the hazard forward and check the actor first.
		point3f *start = &actor->hazard_position;
		point3f end;
		end.x = actor->hazard_velocity.i * k_hazard_prediction_seconds + start->x;
		end.y = actor->hazard_velocity.j * k_hazard_prediction_seconds + start->y;
		end.z = actor->hazard_velocity.k * k_hazard_prediction_seconds + start->z;
		vector3f hazard_path;
		vector3d_from_points3d(start, &end, &hazard_path);
		point3f *position = &actor->position;
		extra_clearance += actor->hazard_radius;
		threatens_actor = point_to_segment_distance_squared(position, start, &hazard_path) < extra_clearance * extra_clearance;

		// Check the destination only if a caller needs it or the crossing test.
		if (actor->has_valid_path && (threatens_destination_out || crosses_route_out))
		{
			point3f destination;
			path_point_get_world_position(&actor->path_destination, &destination);
			real reach = actor->hazard_radius;
			threatens_destination = point_to_segment_distance_squared(&destination, start, &hazard_path) < reach * reach;

			// If the actor and destination are clear, test the stretch ahead along path_direction.
			// Its length comes from the scaled direction vector, independently of the destination.
			if (crosses_route_out && actor->is_moving && !threatens_actor && !threatens_destination)
			{
				vector3f segment_vector;
				segment_vector.i = actor->path_direction.i * k_path_direction_scale;
				segment_vector.j = actor->path_direction.j * k_path_direction_scale;
				segment_vector.k = actor->path_direction.k * k_path_direction_scale;
				reach = actor->hazard_radius;
				if (segment_to_segment_distance_squared(position, &segment_vector, start, &hazard_path) < reach * reach)
					crosses_route = true;
				else
					crosses_route = false;
			}
		}
		else
		{
			threatens_destination = threatens_actor;
			crosses_route = false;
		}
	}
	if (threatens_destination_out)
		*threatens_destination_out = threatens_destination;
	if (threatens_actor_out)
		*threatens_actor_out = threatens_actor;
	if (crosses_route_out)
		*crosses_route_out = crosses_route;
}

// Rates how much an actor on foot wants to keep away from a nearby hazard. Gives none if the actor has not
// perceived the hazard, if the hazard is attached to it or out of range, or if the actor pursues aggressively.
// Gives high if the hazard's path threatens the actor or crosses its route, otherwise the minimum.
// A threat to the destination or a crossing adds the claimed firing position to the actor's history of four.
// A new entry gets is_marked set, a repeat stays as it is. Searches skip positions in the history or
// consider them last.
// @retail 0x1a92b0
short __stdcall actor_behavior_avoid_threat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->hazard_type != _hazard_none &&
		prop_node_get(actor->hazard_prop_ref_index)->state >= _prop_perceived &&
		!actor->is_hazard_attached)
	{
		real range = actor->hazard_bounds_radius + k_hazard_reaction_margin;
		if (!(actor->hazard_midpoint_distance_squared > range * range) && !actor->is_pursuing_aggressively)
		{
			bool threatens_destination;
			bool threatens_actor;
			bool crosses_route;

			result = k_actor_priority_minimum;
			actor_check_threat_path(actor_index, 0.0f, &threatens_destination, &threatens_actor, &crosses_route);
			if (threatens_destination || (crosses_route && !threatens_actor))
			{
				if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
					actor_remember_firing_position(actor_index, actor->claimed_firing_position, true);
			}
			if (threatens_actor || crosses_route)
				result = k_actor_priority_high;
		}
	}
	return result;
}

// Returns NONE when the hazard is gone or sticks to the actor and continue otherwise.
// @retail 0x1a93c0
short __stdcall actor_behavior_avoid_threat_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_continue;

	if (actor->hazard_type == _hazard_none || actor->is_hazard_attached)
		result = g_actor_behavior_result_none;
	return result;
}

// Try to move to a firing position away from the hazard and always return true.
// If the search finds no position, the actor holds still and releases its claim.
// @retail 0x1a9400
bool __stdcall actor_behavior_avoid_threat_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->can_update_path && actor->hazard_type)
	{
		byte *buffer = ai_scratch_buffer_get();
		s_firing_position_search search;
		long displaced_actor_index;
		bool has_valid_search_path;
		s_reference reference;

		memset(&search, 0, sizeof(search));
		search.type = _firing_position_search_avoid_hazard;
		search.allows_flagged_positions = true;
		search.allows_perches = true;
		reference = firing_position_search_with_fallback(&search, actor_index, NULL,
			&displaced_actor_index, buffer, &has_valid_search_path);
		actor_adopt_firing_position(actor_index, reference, displaced_actor_index, buffer, has_valid_search_path, true);
		ai_scratch_buffer_release(buffer);
	}
	return true;
}

#pragma inline_depth(0)
// Fire at a tracked target rated at least _threat_perceived. Otherwise watch the hazard,
// or the target if the hazard is gone.
// @retail 0x1a94b0
void __stdcall actor_behavior_avoid_threat_control(long actor_index, s_slot *slot)
{
	// With inlining off, the actor lookup stays written out to match the original code.
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));

	if (actor->prop_ref_index != NONE)
	{
		s_prop_tracking_view *view = prop_view_get_by_index(actor->prop_ref_index);
		if (view && view->threat_level >= _threat_perceived)
		{
			actor->wants_to_fire = true;
			actor->aiming_mode = _actor_aim_to_fire;
			actor->aiming_direction_type = _actor_direction_target;
			return;
		}
	}
	if (actor->hazard_type > _hazard_none)
	{
		actor->aiming_mode = _actor_aim_requested;
		actor->aiming_direction_type = _actor_direction_hazard;
	}
	else
	{
		actor->aiming_mode = _actor_aim_requested;
		actor->aiming_direction_type = _actor_direction_target;
	}
}
#pragma inline_depth(255)

// Rates the priority of evading a hazard while driving a strafing vehicle.
// Uses the tests in actor_behavior_avoid_threat_priority with extra clearance around the driver.
// @retail 0x1a9540
short __stdcall actor_behavior_driver_evasion_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->steering_mode == _actor_steer_strafing_vehicle &&
		actor->hazard_type != _hazard_none &&
		prop_node_get(actor->hazard_prop_ref_index)->state >= _prop_perceived &&
		!actor->is_hazard_attached)
	{
		real range = actor->hazard_bounds_radius + k_hazard_reaction_margin;
		if (!(actor->hazard_midpoint_distance_squared > range * range) && !actor->is_pursuing_aggressively)
		{
			bool threatens_destination;
			bool threatens_actor;
			bool crosses_route;

			result = k_actor_priority_minimum;
			actor_check_threat_path(actor_index, k_driver_extra_clearance, &threatens_destination, &threatens_actor,
				&crosses_route);
			if (threatens_destination || (crosses_route && !threatens_actor))
			{
				if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
					actor_remember_firing_position(actor_index, actor->claimed_firing_position, true);
			}
			if (threatens_actor || crosses_route)
				result = k_actor_priority_high;
		}
	}
	return result;
}

// Start driver evasion and always return true. Reset the time clear of danger
// and request a callout if the actor has a unit.
// @retail 0x1a9660
bool __stdcall actor_behavior_driver_evasion_start(long actor_index, s_slot *slot)
{
	s_driver_evasion_slot *state = (s_driver_evasion_slot *)slot;

	state->clear_ticks = 0;
	long unit_index = actor_get(actor_index)->unit_index;
	if (unit_index != NONE)
		vocalization_request(_dialogue_driver_evasion, unit_index, NONE, NONE, NONE, NULL);
	return true;
}

// Return continue while the driver evades the hazard and waits for the route ahead to clear.
// Return NONE if the hazard disappears. Switch to repositioning after more than a second
// with neither the driver nor the tested segment at risk. Danger at the destination alone
// does not reset the timer.
// @retail 0x1a96b0
short __stdcall actor_behavior_driver_evasion_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_driver_evasion_slot *state = (s_driver_evasion_slot *)slot;
	short result = g_actor_behavior_result_continue;

	if (actor_get(actor_index)->hazard_type == _hazard_none)
	{
		result = g_actor_behavior_result_none;
	}
	else
	{
		bool threatens_actor;
		bool crosses_route;
		actor_check_threat_path(actor_index, k_driver_extra_clearance, NULL, &threatens_actor, &crosses_route);
		if (!threatens_actor && !crosses_route)
		{
			if ((real)state->clear_ticks * g_game_time_globals->seconds_per_tick > k_driver_clear_seconds)
				result = _behavior_vehicle_reposition;
			else
				state->clear_ticks++;
		}
		else
		{
			state->clear_ticks = 0;
		}
	}
	return result;
}

// Alert states 1 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_dive_trigger_mask = k_alert_on_foot_mask;

s_slot_trigger_handler g_actor_behavior_dive_trigger =
{
	_behavior_dive_trigger, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_dive_trigger
};

static c_slot_mask_initializer actor_dive_trigger_initialize_mask(g_actor_behavior_dive_trigger.mask, g_actor_behavior_dive_trigger_mask);

// Alert states 1 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_avoid_threat_mask = k_alert_on_foot_mask;

s_slot_action_handler g_actor_behavior_avoid_threat =
{
	{
		_behavior_avoid_threat, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_avoid_threat_priority, actor_behavior_avoid_threat_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_avoid_threat_move, 0, actor_behavior_avoid_threat_control
};
static c_slot_mask_initializer actor_avoid_threat_initialize_mask(g_actor_behavior_avoid_threat.head.mask, g_actor_behavior_avoid_threat_mask);

// Alert states 1 to 9, driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_driver_evasion_mask = k_alert_driver_mask;

s_slot_action_handler g_actor_behavior_driver_evasion =
{
	{
		_behavior_driver_evasion, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_driver_evasion_priority, actor_behavior_driver_evasion_evaluate, actor_behavior_driver_evasion_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	slot_start_true, 0, actor_behavior_driver_evasion_control
};
static c_slot_mask_initializer actor_driver_evasion_initialize_mask(g_actor_behavior_driver_evasion.head.mask, g_actor_behavior_driver_evasion_mask);

// Try a sideways dodge and return true if the unit accepts the animation.
// The actor must roughly face the target: the dot product of its forward vector and the direction to the
// target must exceed 0.4. It dodges to a clear side perpendicular to that direction.
// The horizontal test skips that limit if the target has no horizontal direction, in which case the
// actor uses its own heading.
// @retail 0x1ae820
bool actor_try_evade_sideways(long actor_index)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->vehicle_index != NONE)
		goto done;
	if (actor_has_uninterruptible_animation(actor_index))
		goto done;
	if (actor->prop_ref_index == NONE || actor->is_airborne || actor->unit_index == NONE)
		goto done;
	{
		s_unit_definition *unit_definition = (s_unit_definition *)
			g_tag_instances[ai_object_get(actor->unit_index)->definition_index & k_tag_index_mask].bytes;
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_ref_index));
		if (!view || !(unit_definition->unit.distance_of_evade_anim > g_math_real_zero))
			goto done;
		point2f heading;
		real alignment;
		// Characters with the flying flag include elevation in the alignment test.
		// That flag also sets is_flying, so the later clearance test rejects the dodge.
		if (character_general_settings_get(actor->character_index)->flags & k_character_flying_flag)
		{
			alignment = dot3f(&view->direction_to_object, &actor->forward);
		}
		else
		{
			heading = view->direction_to_object.xy;
			if (!(normalize2d(&heading) > g_math_real_zero))
				goto choose_side;
			alignment = actor->forward.i * heading.x + actor->forward.j * heading.y;
		}
		if (!(alignment > k_evade_minimum_alignment))
			goto done;
choose_side:
		long side = _evade_either_side;
		heading = view->direction_to_object.xy;
		if (normalize2d(&heading) == g_math_real_zero)
		{
			heading = actor->forward.xy;
		}
		bool has_clear_horizontal_trace;
		s_path_trace_result trace;
		// The whole dodge must fit on the chosen side. The test writes the low short of side.
		if (actor_choose_evasion_direction(&heading, actor_index, unit_definition->unit.distance_of_evade_anim, (short *)&side,
			0.0f, &has_clear_horizontal_trace, &trace))
		{
			long animation_name = (short)side == _evade_right ? _animation_evade_right : _animation_evade_left;
			// The animation request takes the two facing coordinates as 32-bit values.
			if (actor_can_play_animation(actor_index, animation_name))
				result = actor_request_animation(actor_index, animation_name, (long const *)&heading);
		}
	}
done:
	return result;
}

// Request a sideways dodge and return no replacement behavior, even on success.
// Pressure or a close target can prompt the dodge if the actor is outside
// the player's firing line and is not entering it.
// @retail 0x1aea20
short __stdcall actor_behavior_evade_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	s_character_evade_settings *settings = (s_character_evade_settings *)actor_get_character_evasion_settings(actor_index);
	if (settings)
	{
		long target_prop_ref_index = actor->prop_ref_index;
		s_prop_node_view *target = prop_node_get(target_prop_ref_index);
		real pressure_threshold = settings->minimum_pressure;
		if (target_prop_ref_index != NONE && target->visual_detection_level >= _detection_faint &&
			!actor->entering_player_firing_line && !actor->in_player_firing_line &&
			(pressure_threshold > g_math_real_zero && actor->smoothed_threat > pressure_threshold ||
				settings->proximity_threshold > target->distance))
		{
			long last_evade_time = actor->times[_evade_timer];
			if (last_evade_time == NONE ||
				(real)(g_game_time_globals->game_time - last_evade_time) * g_game_time_globals->seconds_per_tick >
					settings->cooldown_time)
			{
				real random_fraction = random_draw_fraction(&g_random_seeds->deterministic_seed);
				if (ai_probability_per_tick(settings->evade_chance) > random_fraction && actor_try_evade_sideways(actor_index))
				{
					actor->smoothed_threat = 0.0f;
					actor->times[_evade_timer] = g_game_time_globals->game_time;
					actor->has_evaded = true;
					ai_dialogue_request_actor_line(_dialogue_evade, actor_index, NULL, NONE, NONE);
				}
			}
		}
	}
	return result;
}

// Alert states 7 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_evade_trigger_mask = k_combat_on_foot_mask;

s_slot_trigger_handler g_actor_behavior_evade_trigger =
{
	_behavior_evade_trigger, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_evade_trigger
};
static c_slot_mask_initializer actor_evade_trigger_initialize_mask(g_actor_behavior_evade_trigger.mask, g_actor_behavior_evade_trigger_mask);

// A bias lets a dive beat a better aligned sideways evade.
struct s_actor_dive_animation
{
	long action_name;
	short axis;
	short unknown06;
	real score_bias;
};

s_actor_dive_animation g_actor_dive_animation_table[] =
{
	{_animation_dive_left, _evade_left, 0, k_dive_score_bias},
	{_animation_evade_left, _evade_left, 0, 0.0f},
	{_animation_dive_right, _evade_right, 0, k_dive_score_bias},
	{_animation_evade_right, _evade_right, 0, 0.0f},
	{_animation_dive_forward, _evade_forward, 0, k_dive_score_bias},
	{_animation_dive_back, _evade_back, 0, k_dive_score_bias},
	{NONE, NONE, 0, 0.0f}
};

#pragma inline_depth(0)
// Chooses a dive or sideways evade animation and returns true if the unit accepts it.
// The actor needs clearance on the chosen side. The playable animations are ranked by how well they line up with
// it, plus a bias that favors dives. Dives forward and back request the same facing.
// For _evade_back the original tests the clearance opposite heading but ranks the animations along heading.
// The dive can therefore go the opposite way from the one that was tested.
// @retail 0x1a8a10
bool actor_try_dive_animation(long actor_index, point2f const *heading, short side, real distance, real vertical_distance)
{
	// With inlining off, the actor lookup stays written out to match the original code.
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
	bool result = false;
	// A clear horizontal trace through open space can still end above a drop with no landing.
	bool has_clear_horizontal_trace;
	s_path_trace_result trace;
	if (actor->vehicle_index == NONE &&
		actor_choose_evasion_direction(heading, actor_index, distance, &side, vertical_distance, &has_clear_horizontal_trace, &trace))
	{
		point2f scoring_direction;
		switch (side)
		{
		case _evade_left:
			scoring_direction.x = 0.0f - heading->y;
			scoring_direction.y = heading->x;
			break;
		case _evade_right:
			scoring_direction.x = heading->y;
			scoring_direction.y = 0.0f - heading->x;
			break;
		case _evade_forward:
			scoring_direction.x = heading->x;
			scoring_direction.y = heading->y;
			break;
		case _evade_back:
			scoring_direction.x = heading->x;
			scoring_direction.y = heading->y;
			break;
		default:
			__assume(0);
		}

		real axis_values[k_dive_axis_count];
		// Project the chosen direction onto the four animation axes.
		vector2f left;
		left.i = 0.0f - actor->forward.j;
		left.j = actor->forward.i;
		real facing_i = actor->forward.i;
		real facing_j = actor->forward.j;
		axis_values[_evade_forward] = facing_i * scoring_direction.x + facing_j * scoring_direction.y;
		axis_values[_evade_left] = left.i * scoring_direction.x + left.j * scoring_direction.y;
		axis_values[_evade_back] = 0.0f - axis_values[_evade_forward];
		axis_values[_evade_right] = 0.0f - axis_values[_evade_left];

		// Keep the first playable animation at the highest score above the threshold.
		long best_animation = NONE;
		short best_axis = NONE;
		real best_score = k_dive_score_floor;
		s_actor_dive_animation *entry = g_actor_dive_animation_table;
		do
		{
			real const &bias = entry->score_bias;
			short const &axis = entry->axis;
			long const &identifier = entry->action_name;
			if (axis_values[axis] + bias > best_score && actor_can_play_animation(actor_index, identifier))
			{
				best_axis = axis;
				best_animation = identifier;
				best_score = axis_values[best_axis] + bias;
			}
			entry++;
		}
		while (entry->action_name != NONE);

		// Reuse the first two scores for the horizontal facing required by this animation.
		if (best_animation != NONE)
		{
			switch (best_axis)
			{
			case _evade_left:
				axis_values[0] = scoring_direction.y;
				axis_values[1] = 0.0f - scoring_direction.x;
				break;
			case _evade_right:
				axis_values[0] = 0.0f - scoring_direction.y;
				axis_values[1] = scoring_direction.x;
				break;
			case _evade_forward:
				axis_values[0] = scoring_direction.x;
				axis_values[1] = scoring_direction.y;
				break;
			case _evade_back:
				// This is the facing of a forward dive, so the backward animation moves away from scoring_direction.
				axis_values[0] = scoring_direction.x;
				axis_values[1] = scoring_direction.y;
				break;
			}
			// The request copies the two facing coordinates as 32-bit words.
			result = actor_request_animation(actor_index, best_animation, (long const *)axis_values);
		}
	}
	return result;
}
#pragma inline_depth(255)
