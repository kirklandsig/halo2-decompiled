// @flags /O2 /arch:SSE /Gr
// The Sentinel, a flying actor, attacks a vehicle or rider from above in place of ordinary melee.
// Start at actor_behavior_vehicle_melee_priority for the decision and actor_behavior_vehicle_melee_move
// for the approach and strikes. The actor can request another strike each time its animation permits.
// The behavior slot records horizontal range separately from the height test for a strike.
// Ordinary melee shares the cooldown callback. Retreat shares the callback that clears a saved reference.

#include "collision_flags.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include <math.h>
#include "actor_movement_goals.h"
#include "actor_behavior_vehicle_melee.h"
#include "view_projection_and_weather.h"
#include "actor_path_movement.h"
#include "ai.h"
#include "object_queries.h"
#include "simulation_entity_create.h"
#include "random_fraction.h"
#include "character_tag_accessors.h"
#include "game_time_conversion.h"
#include "unit_animation_control.h"
#include "actor_behavior.h"
#include "vector_basis_and_quaternion.h"

enum
{
	_marker_vehicle_melee_first = 0x11000799,
	_marker_vehicle_melee_second = 0x1100079a,
	k_vehicle_phantom_power_button = 0x2000
};

#define k_maximum_vehicle_melee_seconds 4.0f
#define k_vehicle_melee_horizontal_range 2.0f
#define k_vehicle_melee_trace_depth 4.0f
#define k_vehicle_melee_approach_height 2.5f
#define k_vehicle_melee_boost_cosine 0.9f

struct s_vehicle_melee_slot
{
	s_slot_header header;
	bool is_within_horizontal_range;
	byte unknown0d[3];
	long approach_start_time;
	long attack_start_time;
	bool has_started_attack;
	byte unknown19[3];
	long prop_ref_index;
	byte unknown20[0x40 - 0x20];
};

CHECK_SIZE(s_vehicle_melee_slot, sizeof(s_slot));
CHECK_OFFSET(s_vehicle_melee_slot, prop_ref_index, 0x1c);

// Vehicle melee saves a prop reference, the actor's record of its target. Retreat saves the
// index of the actor it is fleeing.
struct s_saved_reference_slot
{
	s_slot_header header;
	byte behavior_data[0x1c - sizeof(s_slot_header)];
	long saved_reference_index;
	byte remaining_data[sizeof(s_slot) - 0x20];
};
CHECK_SIZE(s_saved_reference_slot, sizeof(s_slot));
CHECK_OFFSET(s_saved_reference_slot, saved_reference_index, 0x1c);

// Measures horizontal range using the first two coordinates of each position.
// Keep both distance calculations for the original compiler. The priority check squares dx separately.
PRIVATE inline real distance2d(point2f const *first, point2f const *second)
{
	real dx = first->x - second->x;
	real dy = first->y - second->y;

	return (real)sqrt(dx * dx + dy * dy);
}

// Converts the elapsed melee cooldown from ticks to seconds.
PRIVATE inline real game_ticks_to_seconds(long ticks)
{
	return (real)ticks * g_game_time_globals->seconds_per_tick;
}

// Rounds the attack time limit to whole ticks.
// Keep the x87 rounding here. The approach timeout uses the out-of-line conversion.
PRIVATE inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_game_time_globals->ticks_per_second * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

// Returns true if the lookup for the actor's unit finds both attack markers.
// Markers are named places on a model. A parent or holder can supply them.
// @retail 0x1c0290
bool actor_has_vehicle_melee_markers(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor->unit_index != NONE)
	{
		s_object_marker marker;

		if (object_find_markers(actor->unit_index, _marker_vehicle_melee_first, &marker, 1, false))
		{
			long object_index = actor->unit_index;

			if (object_find_markers(object_index, _marker_vehicle_melee_second, &marker, 1, false))
			{
				result = true;
			}
		}
	}
	return result;
}

// Measures horizontal range for the initial decision to attack.
PRIVATE __forceinline real point2f_distance(point2f const *first, point2f const *second)
{
	real dx = first->x - second->x;
	real dy = first->y - second->y;
	dx *= dx;
	return (real)sqrt(dx + dy * dy);
}

// Returns high priority for a successful attack roll and no priority otherwise.
// The actor needs both attack markers and a vehicle or rider within horizontal range.
// Each priority check makes a fresh roll once the cooldown has expired.
// @retail 0x1c0300
short __stdcall actor_behavior_vehicle_melee_priority(long actor_index)
{
	long result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE && actor_has_vehicle_melee_markers(actor_index))
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_observation_view *observation = prop_node_observation(node);
		s_character_melee_settings *entry;

		if ((observation->vehicle_index != NONE || object_header_get(node->object_index)->type == _object_kind_vehicle) &&
			(entry = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index)) != NULL &&
			entry->initiation_range >= point2f_distance((point2f const *)&observation->position, (point2f *)&actor->position) &&
			(actor->times[k_melee_timer] == NONE ||
				game_ticks_to_seconds(g_game_time_globals->game_time - actor->times[k_melee_timer]) > entry->cooldown_time) &&
			ai_probability_per_tick(entry->attack_probability) > random_draw_fraction(&g_random_seeds->deterministic_seed))
		{
			result = k_actor_priority_high;
		}
	}
	return result;
}

// Decides whether to continue vehicle melee against the same target. Both markers must still be present.
// A blocking animation postpones the vehicle and limit checks. Ending rules out vehicle melee for the rest
// of this decision. The volatile read matches the original's code.
// @retail 0x1c04f0
short __stdcall actor_behavior_vehicle_melee_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_melee_slot *state = (s_vehicle_melee_slot *)slot;
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index == state->prop_ref_index && actor->current_target_prop_ref_index != NONE &&
		actor_has_vehicle_melee_markers(actor_index))
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_observation_view *observation = prop_node_observation(node);

		// Wait for the animation before checking the vehicle and timers.
		long own_unit_index = actor->unit_index;
		if (unit_animation_blocks_new_action(own_unit_index))
		{
			result = g_actor_behavior_result_continue;
		}
		else if (observation->vehicle_index != NONE || object_header_get(node->object_index)->type == _object_kind_vehicle)
		{
			s_character_melee_settings *entry = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
			bool started = *(volatile bool const *)&state->has_started_attack;
			real horizontal_distance = distance2d((point2f const *)&observation->position, (point2f *)&actor->position);

			result = g_actor_behavior_result_continue;
			// Reaching striking range replaces both pursuit limits with a four-second timer.
			if (started)
			{
				int now = g_game_time_globals->game_time;
				long maximum_attack_ticks = game_seconds_to_ticks_round(k_maximum_vehicle_melee_seconds);
				if (now - state->attack_start_time > maximum_attack_ticks)
				{
					result = g_actor_behavior_result_none;
				}
			}
			else if (horizontal_distance > entry->pursuit_range)
			{
				result = g_actor_behavior_result_none;
			}
			else
			{
				long current_time = g_game_time_globals->game_time;
				if (current_time - state->approach_start_time >
					game_time_seconds_to_ticks(entry->maximum_pursuit_time))
				{
					result = g_actor_behavior_result_none;
				}
			}
		}
	}
	// Ending the attack rules it out for this decision.
	if (result == g_actor_behavior_result_none)
	{
		g_actor_behavior_handler_table[_behavior_vehicle_melee]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
	}
	return result;
}

// Guides the approach from above and returns true if the actor cannot update its path or the goal update succeeds.
// Requests a strike when the target is in range and the animation allows it.
// The approach goal lies above the point hit by a downward trace that starts above the target.
// A failed approach can return false after requesting a strike.
// @retail 0x1c0670
bool __stdcall actor_behavior_vehicle_melee_move(long actor_index, s_slot *slot)
{
	s_vehicle_melee_slot *state = (s_vehicle_melee_slot *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
	s_character_melee_settings *entry = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
	point3f position;

	// Measure against the live target even when the path cannot change.
	object_get_world_position(node->object_index, &position);
	state->is_within_horizontal_range = false;
	if (k_vehicle_melee_horizontal_range > distance2d((point2f *)&position, (point2f *)&actor->position))
	{
		real height;

		state->is_within_horizontal_range = true;
		height = actor->position.z - position.z;
		if (height >= 0.0f && entry->strike_range > height)
		{
			// Entering strike range starts the timer even if the animation blocks the request.
			if (!state->has_started_attack)
			{
				s_game_time_globals *game = g_game_time_globals;
				state->has_started_attack = true;
				state->attack_start_time = game->game_time;
			}
			long unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				s_unit_request action;

				action.type = _unit_request_melee;
				action.melee_animation.animation_variant = _actor_strike_normal;
				action.melee_animation.has_melee_facing = false;
				unit_request_dispatch(actor->unit_index, &action);
			}
		}
	}

	// Trace down from above the target, ignoring both the attacker and the target.
	if (actor->can_update_path)
	{
		vector3f probe;
		s_collision_test_result collision;

		collision.material_type = NONE;
		probe.i = g_real_math_down3d->i * k_vehicle_melee_trace_depth;
		probe.j = g_real_math_down3d->j * k_vehicle_melee_trace_depth;
		probe.k = g_real_math_down3d->k * k_vehicle_melee_trace_depth;
		position.x += g_real_math_up3d->i;
		position.y += g_real_math_up3d->j;
		position.z += g_real_math_up3d->k;
		if (collision_trace_line((k_collision_camera_obstruction_mask | k_collision_leaving_solid_flag),
			&position, &probe, node->object_index, actor->unit_index, &collision))
		{
			long target_root_index = object_get_root(node->object_index);
			s_actor_point_target target;

			point3f point;

			point.x = g_real_math_up3d->i * k_vehicle_melee_approach_height + collision.point.x;
			point.y = g_real_math_up3d->j * k_vehicle_melee_approach_height + collision.point.y;
			point.z = g_real_math_up3d->k * k_vehicle_melee_approach_height + collision.point.z;
			target.point = point;
			target.binding_index = NONE;
			return actor_set_point_goal(actor_index, &target, NONE, target_root_index, true);
		}
		return false;
	}
	return true;
}

// Starts the approach and always returns true. Records the target and time, resets the attack flags
// and clears the actor's path and goal.
// @retail 0x1c0430
bool __stdcall actor_behavior_vehicle_melee_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_melee_slot *state = (s_vehicle_melee_slot *)slot;

	state->is_within_horizontal_range = false;
	state->has_started_attack = false;
	state->approach_start_time = g_game_time_globals->game_time;
	state->attack_start_time = g_game_time_globals->game_time;
	state->prop_ref_index = actor->current_target_prop_ref_index;
	actor_reset_state(actor_index);
	return true;
}

// Notes the time at which the melee ended, to space out the next one. The behavior g_actor_behavior_melee
// uses the same function.
// @retail 0x1c04c0
void __stdcall actor_behavior_melee_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->times[k_melee_timer] = g_game_time_globals->game_time;
}

// Normalizes the horizontal heading in place and returns true if it is long enough to normalize.
// A shorter heading stays unchanged and cannot be used to compare directions.
PRIVATE __forceinline bool point2f_normalize_succeeds(point2f *vector)
{
	return normalize2d(vector) > 0.0f;
}

// Writes the horizontal offset from the attacker to its target.
PRIVATE __forceinline void actor_vehicle_melee_offset2d(point2f const *first, point2f const *second, point2f *out)
{
	out->x = second->x - first->x;
	out->y = second->y - first->y;
}

// Chooses between powering phantom forces and allowing a flight boost during the attack.
// Within horizontal range the actor presses the phantom power button of its own unit. If that unit is a
// vehicle with phantom shapes, the button powers the forces these shapes exert on bodies that overlap them.
// Height matters only for the strike.
// Farther away the actor can boost only while following a path and facing the target.
// @retail 0x1c0a30
void __stdcall actor_behavior_vehicle_melee_control(long actor_index, s_slot *slot)
{
	s_vehicle_melee_slot *state = (s_vehicle_melee_slot *)slot;

	if (state->is_within_horizontal_range)
	{
		s_actor_view *actor = actor_get(actor_index);
		actor->unit_action_requests = actor->unit_action_requests | k_vehicle_phantom_power_button;
	}
	else
	{
		if (actor_get(actor_index)->has_valid_path &&
			actor_get(actor_index)->route_status == k_route_following)
		{
			s_actor_view *actor = actor_get(actor_index);
			s_prop_observation_view *observation = prop_node_observation(prop_node_get(actor->current_target_prop_ref_index));
			point2f direction;
			point2f facing;

			actor_vehicle_melee_offset2d((point2f const *)&actor->position,
				(point2f const *)&observation->position, &direction);
			if (point2f_normalize_succeeds(&direction))
			{
				facing = actor->forward.xy;
				if (point2f_normalize_succeeds(&facing) &&
					direction.y * facing.y + direction.x * facing.x > k_vehicle_melee_boost_cosine)
				{
					actor->can_flight_boost = true;
				}
			}
		}
	}
}

// Clears the saved index if it matches the removed actor (retreat) or prop reference (vehicle melee).
// @retail 0x1c0b60
void __stdcall actor_behavior_release_reference(long actor_index, s_slot *slot, long index)
{
	s_saved_reference_slot *state = (s_saved_reference_slot *)slot;

	if (state->saved_reference_index == index)
	{
		state->saved_reference_index = NONE;
	}
}

// The mask NONE is -1, so all bits are set and the mask allows every alert and movement state.
s_slot_action_handler g_actor_behavior_vehicle_melee =
{
	{
		_behavior_vehicle_melee, _slot_action, NONE, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_melee_priority, actor_behavior_vehicle_melee_evaluate,
		actor_behavior_vehicle_melee_start, actor_behavior_melee_stop, NONE, {0},
		0, actor_behavior_release_reference, slot_release_nothing, 0, 0, 0, 0
	},
	actor_behavior_vehicle_melee_move, 0, actor_behavior_vehicle_melee_control
};
