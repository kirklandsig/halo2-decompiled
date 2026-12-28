// @flags /O2 /arch:SSE /Gr
/* How an actor follows its path: aiming at the current point, going on to the next one and noticing that
   it has arrived. Also directional moves and pauses that take the place of the path, the change of a
   movement vector into another frame, and the idle animations. Start at actor_update_path_following. */

#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "globals.h"
#include "real_math_types.h"
#include "path_point_positions.h"
#include "actor_path_movement.h"
#include "slot_handler.h"
#include "actor_path_following.h"
#include "ai.h"
#include "path_node_bindings.h"
#include "actor_path_planning.h"
#include "vector_basis_and_quaternion.h"
#include "character_tag_accessors.h"
#include "unit_animation_layers.h"
#include "unit_animation_control.h"
#include "game_time_conversion.h"
#include "x87_round.h"
#include "unit_requests.h"
#include <string.h>

#define k_vehicle_pass_through_margin 0.5f
#define k_idle_return_blend_seconds 0.2f

enum
{
	k_idle_alert_cutoff = 6
};

/* Write the object's forward vector in world space, using the parent node if attached.
   This call is inline in actor_transform_movement_input to match the original. */
__forceinline void object_get_forward(long object_index, vector3f *forward);

// Start the actor toward the current waypoint. Mark it as moving and the waypoint as not yet reached.
// Store the full world-space offset to the waypoint in path_direction. Steering also uses its length.
// Flyers measure from the vehicle or unit. Other actors use their cached position.
// @retail 0x1f2fe0
void actor_path_update_direction(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	point3f position;
	s_actor_path_point *point;

	actor->has_reached_waypoint = false;
	actor->is_moving = true;
	if (actor->is_flying)
	{
		if (actor->vehicle_index != NONE)
			ai_object_get_position(actor->vehicle_index, &position);
		else
			ai_object_get_position(actor->unit_index, &position);
	}
	else
	{
		position = actor->position;
	}

	point = &actor->path[actor->path_index];
	if (point->node.binding_index == NONE)
	{
		vector3d_from_points3d(&position, &point->node.point, &actor->path_direction);
	}
	else
	{
		point3f world;

		path_point_get_world_position(&point->node, &world);
		vector3d_from_points3d(&position, &world, &actor->path_direction);
	}
}

// Advances the actor to the next waypoint and returns true if there is one.
// At the last point, a complete path triggers arrival and a partial path stops short.
// @retail 0x1f3100
bool actor_path_advance(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->route_status == k_route_following && actor->has_valid_path)
	{
		if (actor->path_index < actor->path_count - 1)
		{
			actor->path_index++;
			actor_path_update_direction(actor_index);
			result = true;
		}
		else if (actor->is_path_complete)
		{
			actor_on_path_arrival(actor_index, true);
			actor->is_moving = false;
		}
		else
		{
			actor->route_status = k_route_incomplete;
			actor->is_moving = false;
		}
	}

	return result;
}

// Check for arrival and aim at the current waypoint. First, replan a following or failed route
// if the actor may update it and has not yet attempted a search this tick.
// An actor that is no longer following a valid path stops and loses its path.
// @retail 0x1f3190
void actor_update_path_following(long actor_index)
{
	bool can_update_path = actor_moving_get(actor_index)->can_update_path;
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (can_update_path && !actor->has_attempted_path_search)
	{
		if (actor_is_following_path(actor_index) || actor->route_status == k_route_failed)
			actor_plan_path(actor_index, 0);
	}

	actor_path_finish_on_arrival(actor_index);
	if (actor_moving_get(actor_index)->has_valid_path && actor_moving_get(actor_index)->route_status == k_route_following)
	{
		actor_path_update_direction(actor_index);
	}
	else
	{
		actor->is_moving = false;
		actor->has_reached_waypoint = false;
		actor->has_valid_path = false;
	}
}

/* Tests whether the actor has reached its destination. For a pass-through goal without a vehicle,
   the actor must be on the last segment and past the plane through the destination perpendicular
   to that segment. The distance from the destination does not matter in this case.
   Otherwise the actor must be inside the arrival radius. For a pass-through goal in a vehicle,
   the radius grows by 0.5 units if the unit is moving away from the destination. */
// @retail 0x1f3230
bool actor_has_reached_destination(long actor_index, real radius)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_path_node_position *target = &actor->destination;
	point3f *position = &actor->position;
	vector3f delta;
	real distance_squared;

	// A destination on a moving object travels with it.
	if (target->binding_index == NONE)
	{
		vector3d_from_points3d(&target->point, position, &delta);
		distance_squared = length_sq3f(&delta);
	}
	else
	{
		point3f point;

		path_point_get_world_position(target, &point);
		vector3d_from_points3d(&point, position, &delta);
		distance_squared = length_sq3f(&delta);
	}
	bool result = false;

	// On foot, passing the goal counts only on the final leg.
	if (actor->vehicle_index == NONE && actor->can_pass_through)
	{
		if (actor->path_index == actor->path_count - 1)
		{
			vector3f segment;
			vector3f offset;

			if (actor->path_index - 1 >= 0)
				path_point_vector_between(&actor->path[actor->path_index - 1].node, target, &segment);
			else
				path_point_vector_between(&actor->path_start, target, &segment);
			path_point_vector_from_world(position, target, &offset);
			result = offset.i * segment.i + segment.j * offset.j + segment.k * offset.k < 0.0f;
		}
	}
	else if (radius * radius > distance_squared)
	{
		result = true;
	}
	else if (actor->can_pass_through)
	{
		// Vehicles get extra room when moving away from the goal.
		radius += k_vehicle_pass_through_margin;
		if (radius * radius > distance_squared)
		{
			s_moving_object *unit = moving_object_get(actor->unit_index);
			vector3f offset;

			path_point_vector_from_world(position, target, &offset);
			if (dot3f(&unit->velocity, &offset) < 0.0f)
				result = true;
		}
	}

	return result;
}

// Reports arrival and returns true when the active path runs out or the actor reaches its destination.
// A failed perch or landing request can still leave the route marked failed.
// @retail 0x1f3430
bool actor_path_finish_on_arrival(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->has_valid_path && actor_moving_get(actor_index)->route_status == k_route_following)
	{
		if (actor->path_index >= actor->path_count)
		{
			result = true;
		}
		else
		{
			real arrival_radius = actor_get_arrival_radius(actor_index);
			result = actor_has_reached_destination(actor_index, arrival_radius);
		}
		if (result)
			actor_on_path_arrival(actor_index, true);
	}

	return result;
}

// Start a move along direction and always return true. The move ends when the actor passes the distance
// limit measured from the plane through point across the direction, gets stuck or runs out of ticks.
// NONE sets no time limit. The plane's d is written this way to match the original's code.
// @retail 0x1f34b0
bool actor_start_directional_move(
	long actor_index, point3f const *point, vector3f const *direction, real distance, short ticks)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	plane3f *plane = &actor->movement_plane;

	plane->n = *direction;
	plane->d = plane->k * point->z + plane->j * point->y + *(real const volatile *)&point->x * plane->i;
	actor->movement_distance_limit = distance;
	actor->movement_override_ticks = ticks;
	actor->has_movement_override = true;
	actor->is_stuck = false;
	return true;
}

// Return true and write the direction if the actor can continue the move this tick.
// Count down the remaining ticks if the move has a time limit.
// Return false if there is no move or if the move ends. Leave direction unchanged in either case.
// @retail 0x1f3540
bool actor_get_movement_override(long actor_index, vector3f *direction)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->has_movement_override)
	{
		result = true;
		if (plane_distance_to_point(&actor->movement_plane, &actor->position) > actor->movement_distance_limit ||
			actor->movement_override_ticks == 0 || actor->is_stuck)
			result = false;
		if (result)
		{
			*direction = actor->movement_plane.n;
			if (actor->movement_override_ticks > 0)
				actor->movement_override_ticks--;
		}
		else
		{
			actor->has_movement_override = false;
			actor->movement_override_ticks = 0;
		}
	}

	return result;
}

// Extend the movement pause to at least the requested number of ticks and always return true.
// A longer pause keeps its remaining time.
// @retail 0x1f3610
bool actor_extend_movement_pause(long actor_index, short ticks)
{
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (actor->movement_pause_ticks < ticks)
		actor->movement_pause_ticks = ticks;
	return true;
}

// Converts a movement vector from the frame of the controlled object to that of the given forward direction.
// Both frames use world up as a reference to find the left axis.
// @retail 0x1f3e40
void __stdcall actor_transform_movement_input(long object_index, vector3f const *forward, vector3f *vector)
{
	// Keep the original forward vectors for the projection, even when the basis normalizes them.
	vector3f normalized_forward;
	vector3f left;
	vector3f up;
	axes_from_forward_and_up(forward, g_real_math_up3d, &normalized_forward, &left, &up);
	vector3f object_forward;
	object_get_forward(object_index, &object_forward);
	vector3f normalized_object_forward;
	vector3f object_left;
	vector3f object_up;
	axes_from_forward_and_up(&object_forward, g_real_math_up3d, &normalized_object_forward, &object_left, &object_up);
	vector3f world;
	real input_i = vector->i;
	world.i = g_real_math_zero_vector3d->i + object_forward.i * input_i;
	world.j = g_real_math_zero_vector3d->j + object_forward.j * input_i;
	world.k = g_real_math_zero_vector3d->k + object_forward.k * input_i;
	real input_j = vector->j;
	world.i += object_left.i * input_j;
	world.j += object_left.j * input_j;
	world.k += object_left.k * input_j;
	real input_k = vector->k;
	world.i += object_up.i * input_k;
	world.j += object_up.j * input_k;
	world.k += object_up.k * input_k;
	vector3f result;
	result.i = dot3f(forward, &world);
	result.j = dot3f(&left, &world);
	result.k = dot3f(&up, &world);
	*vector = result;
}

// The range of delays between random idle requests, in seconds. It comes from the character's idle animation
// block (_character_style_block_idle_animation in character_tag_accessors.cpp).
struct s_character_idle_animation_settings
{
	byte unknown00[4];
	real minimum_delay;
	real maximum_delay;
};
CHECK_SIZE(s_character_idle_animation_settings, 0xc);
CHECK_OFFSET(s_character_idle_animation_settings, minimum_delay, 4);
CHECK_OFFSET(s_character_idle_animation_settings, maximum_delay, 8);

// Requests idle animations at random intervals outside vehicles and tries to stop an idle when it is no longer allowed.
// At rest an idle needs allows_idle_animation. On the move it needs allows_moving_idle_animation.
// An idle that is already playing can go on into movement with allows_idle_animation alone.
// @retail 0x1f3640
void actor_update_idle_animation(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool allowed = false;
	bool playing = false;
	s_character_idle_animation_settings const *settings =
		(s_character_idle_animation_settings const *)actor_get_idle_animation_settings(actor_index);
	if (!actor->is_swarm && settings)
	{
		if (actor->can_play_idle_animation)
		{
			long mode, action;
			if (unit_animation_get_current_names(actor->unit_index, &mode, &action))
				playing = action == _animation_random_idle;
		}

		// Scripted actions, high alertness and pending gestures take precedence.
		if (actor->first_command_script_index != NONE)
			allowed = false;
		else if ((actor->animation_mode == _animation_mode_default && (byte)unit_animation_is_weapon_raised(actor->unit_index)) ||
			actor->alert_state >= k_idle_alert_cutoff)
			allowed = false;
		else
		{
			bool blocked = false;
			if (!playing)
			{
				long unit_index = actor->unit_index;
				blocked = unit_animation_blocks_new_action(unit_index);
			}
			if (blocked)
				allowed = false;
			else if (actor->pending_animation)
				allowed = false;
			else if (!playing && actor->override_ticks > 0)
				allowed = false;
			else
			{
				allowed = (actor->is_moving && actor->allows_moving_idle_animation) ||
					((!actor->is_moving || playing) && actor->allows_idle_animation);
			}
		}

		// Return to the base idle if the current action can no longer play.
		if (playing && !allowed)
		{
			unit_animation_base_change(actor->unit_index, _string_id_current, _string_id_current, _string_id_current,
				_animation_idle, k_idle_return_blend_seconds, false, 0);
		}
		else
		{
			// Start the timer when idling becomes allowed. It pauses while a random idle plays.
			if (!actor->can_play_idle_animation && allowed)
			{
				real seconds = random_real_between(&g_random_seeds->deterministic_seed, 0, 0,
					settings->minimum_delay, settings->maximum_delay);
				real fractional_ticks = (real)g_game_time_globals->ticks_per_second * seconds;
				long ticks;
				ticks = real_to_long(fractional_ticks);
				actor->idle_animation_timer = ticks;
			}
			if (allowed && !playing && --actor->idle_animation_timer <= 0)
			{
				real delay = random_real_between(&g_random_seeds->deterministic_seed, 0, 0,
					settings->minimum_delay, settings->maximum_delay);
				s_actor_view *current = actor_get(actor_index);
				// In a vehicle the timer still restarts, but no idle is requested.
				if (current->vehicle_index == NONE)
				{
					s_unit_request request;
					memset(&request, 0, sizeof(request));
					request.type = _unit_request_play_impulse;
					request.animation_impulse.animation = _animation_random_idle;
					request.animation_impulse.mode = _impulse_blend_long;
					unit_request_dispatch(current->unit_index, &request);
				}
				actor->idle_animation_timer = game_time_seconds_to_ticks(delay);
			}
		}
	}
	actor->can_play_idle_animation = allowed;
}
