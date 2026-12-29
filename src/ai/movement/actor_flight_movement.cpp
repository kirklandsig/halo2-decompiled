// @flags /O2 /Gr /arch:SSE
/* Flying units and flying vehicles that can strafe switch between forward flight and hovering.
   Start at actor_update_flight_movement. Its turn test checks whether the actor can reach
   the waypoint in forward flight.
   Flying vehicles without strafing use actor_forward_flight.cpp. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "object_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include <math.h>

#include "actor_flight_movement.h"
#include "actor_path_maneuvers.h"
#include "simulation_entity_create.h"
#include "view_projection_and_weather.h"
#include "actor_flight_avoidance.h"
#include "actor_flight_turning.h"
#include "actor_path_planning.h"
#include "actor_path_following.h"
#include "actor_path_movement.h"
#include "unit_animation_control.h"
#include "object_queries.h"
#include "actor_state_and_controls.h"
#include "ai_path_locations.h"
#include "value_limits.h"

/* Forward flight limits the desired pitch to 30 degrees when the heading has a horizontal part. */
real g_actor_flight_max_pitch_sine = 0.5f;

#define k_resume_forward_cosine 0.99
#define k_flight_boost_cosine 0.85f

PRIVATE __forceinline real actor_flight_clamp(real value, real minimum, real maximum)
{
	return minimum > value ? minimum : value > maximum ? maximum : value;
}

// Adds the square root of the error, with its sign and the gain of the settings, to the throttle.
PRIVATE __forceinline real actor_flight_correct_throttle(real throttle, real throttle_error, s_character_vehicle_entry const *settings)
{
	long sign = throttle_error < 0.0f ? -1 : 1;
	return (real)(sqrt(fabs((double)throttle_error)) * sign * settings->correction_gain + throttle);
}

// Return true if the velocity and path directions are within about 32 degrees of each other.
// Boost requires this alignment. The order of the sum matches the original's code.
static bool vectors_closely_aligned(vector3f const *velocity, vector3f const *direction)
{
	real alignment = velocity->k * direction->k;
	alignment += velocity->j * direction->j;
	alignment += velocity->i * direction->i;
	return alignment > k_flight_boost_cosine;
}

// Compute facing and throttle for one steering pass. The caller runs another pass in the same tick
// each time the actor reaches a waypoint and has a next one.
// Fly forward when the actor can make the turn. Hover to aim or to approach a tight waypoint.
// Reaching a waypoint leaves the throttle at zero for this pass.
// Only forward flight clears is_blocked. Hovering leaves it unchanged.
// @retail 0x29bab0
void __stdcall actor_update_flight_movement(long actor_index, long object_index, vector3f const *path_offset,
	vector3f *facing_out, short *movement_axis_out, vector3f *throttle_out, bool *is_blocked, bool *reached_waypoint, short pass)
{
	s_actor_view *actor = actor_get(actor_index);
	// Keep the lookup through object_get. Its view of the object holds the up vector as raw bytes,
	// so read the fields through the common object record.
	s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
	long tag_index = object->definition_index;
	s_character_vehicle_entry const *settings = actor_get_character_vehicle_entry(actor_index, tag_index);
	bool is_last_waypoint = false;
	actor->can_turn_freely = false;
	/* Pass 0 saves the last turn angles and throttle for smoothing across all passes this tick. */
	if (!pass)
	{
		actor->previous_flight_yaw = actor->flight_yaw;
		actor->previous_flight_pitch = actor->flight_pitch;
		actor->previous_flight_throttle = actor->flight_throttle;
	}
	if (actor->vehicle_index == NONE)
		actor->animation_mode = actor_choose_animation_mode(actor_index);
	vector3f const *forward = &actor->forward;
	vector3f facing = *forward;
	vector3f throttle = *g_real_math_zero_vector3d;
	vector3f avoidance = *g_real_math_zero_vector3d;
	point3f position;
	object_get_world_position(object_index, &position);
	vector3f direction = *path_offset;
	real distance = normalize3d(&direction);

	// At rest or on arrival only the facing can change.
	if (!settings)
		actor->is_hovering = false;
	else if (!actor->is_moving || *reached_waypoint)
	{
		actor->is_stopped = true;
		actor->is_hovering = false;
		actor_flight_choose_facing(actor_index, object_index, forward, NULL, &facing);
	}
	else
	{
		bool has_next_direction;
		vector3f next_direction;
		if (actor_has_reached_waypoint(actor_index, object_index, &position, distance,
			&is_last_waypoint, &has_next_direction, &next_direction))
		{
			actor->is_stopped = true;
			actor->is_hovering = false;
			*reached_waypoint = true;
			actor_flight_choose_facing(actor_index, object_index, forward, NULL, &facing);
		}
		else
		{
			// Add the offset to the world position as vectors. The turn test uses only the horizontal plane.
			actor_update_path_location(actor_index);
			vector3f target;
			vector3f_add((vector3f const *)&position, path_offset, &target);
			vector2f planar_direction;
			planar_direction.xy = path_offset->xy;
			real planar_distance = normalize2d(&planar_direction.xy);
			vector2f planar_forward;
			planar_forward.xy = forward->xy;
			normalize2d(&planar_forward.xy);
			real left_x = 0.0f - planar_forward.j;
			real half_slowdown_radius = settings->slowdown_radius;
			half_slowdown_radius *= 0.5;
			real clearance = 0.0f >= settings->clearance_radius ? object->bounds_radius : settings->clearance_radius;
			real speed_limit = 1.0f;
			bool can_turn;
			/* A hovering actor must face within about 8 degrees of the waypoint to resume forward flight.
			   An actor that is not hovering can turn to a point ahead of it or farther to the side than
			   the center of its turning circle. On the right, equal sideways distances also count.
			   Inside the turning circle,
			   only an actor already flying forward may continue, and only if it can pass through.
			   For a waypoint that requires a stop, forward flight needs at least half the slowdown radius. */
			if (actor->is_hovering)
			{
				can_turn = !(planar_forward.i * planar_direction.i +
					planar_forward.j * planar_direction.j < k_resume_forward_cosine) &&
					(actor->can_pass_through || !(half_slowdown_radius > planar_distance));
			}
			else
			{
				bool on_left = path_offset->i * left_x + path_offset->j * planar_forward.i > 0.0f;
				real radius = settings->turn_radius;
				point2f center;
				if (on_left)
				{
					center.x = position.x + left_x * radius;
					center.y = position.y + planar_forward.i * radius;
				}
				else
				{
					real negative_radius = -radius;
					center.x = position.x + left_x * negative_radius;
					center.y = position.y + planar_forward.i * negative_radius;
				}
				vector2f to_target;
				vector2d_from_points2d(&center, &target.xy, &to_target.xy);
				if (radius > sqrt(to_target.j * to_target.j + to_target.i * to_target.i))
					can_turn = actor->flight_steering_mode == _flight_steering_forward && actor->can_pass_through;
				else
					can_turn = actor->can_pass_through || !(half_slowdown_radius > planar_distance);
				if (can_turn)
				{
					// Use the original horizontal offset here, before normalization.
					can_turn = dot_product2d((vector2f const *)path_offset, &planar_forward) > 0.0f;
					if (!can_turn)
					{
						vector2f delta;
						vector2d_from_points2d(&center, &target.xy, &delta.xy);
						byte same_side = delta.j * planar_forward.i + delta.i * left_x > 0.0f;
						if (!on_left)
							same_side = !same_side;
						can_turn = same_side;
					}
				}
			}

			// Forward flight steers around obstacles. Hovering uses the push without turning away.
			facing = *path_offset;
			short steering_mode;
			real turn_urgency;
			if (!(settings->goal_facing_distance > planar_distance) && can_turn &&
				!actor->has_facing_override && !actor->movement_aiming_valid)
			{
				bool can_continue_forward = actor_flight_avoid_obstacles(actor_index, object_index,
					&facing, &avoidance, &speed_limit, &turn_urgency, true);
				actor->is_stopped = false;
				if (!can_continue_forward)
				{
					steering_mode = _flight_steering_hover;
					actor->is_hovering = true;
				}
				else
				{
					steering_mode = _flight_steering_forward;
					if (!actor->can_pass_through && settings->slowdown_radius > planar_distance)
					{
						/* Level the heading as vertical throttle takes over. */
						real pitch_scale = 1.0f - MIN(1.0f, (settings->slowdown_radius - planar_distance) /
							(settings->slowdown_radius - half_slowdown_radius));
						facing.k *= pitch_scale;
					}
					if (vector3f_normalize_get_length(&facing) > 0.0f && fabs((double)facing.k) > g_actor_flight_max_pitch_sine)
					{
						real maximum_pitch_cosine = (real)sqrt(1.0f - g_actor_flight_max_pitch_sine * g_actor_flight_max_pitch_sine);
						if (normalize2d(&facing.xy) > 0.0f)
						{
							facing.i *= maximum_pitch_cosine;
							facing.j *= maximum_pitch_cosine;
							facing.k = actor_flight_clamp(facing.k, -g_actor_flight_max_pitch_sine, g_actor_flight_max_pitch_sine);
						}
					}
				}
				if (vector3f_normalize_get_length(&facing) == 0.0f)
					facing = *forward;
			}
			else
			{
				steering_mode = _flight_steering_hover;
				actor->is_stopped = false;
				actor->is_hovering = true;
				if (clearance > planar_distance)
					facing = *forward;
				actor_flight_avoid_obstacles(actor_index, object_index, &facing, &avoidance, &speed_limit, &turn_urgency, false);
			}

			/* The turn scale sets how fast a turn may tighten, as a share of the character's limit for
			   the vehicle. In forward flight it ranges from 0.05 to 1. Unless the actor overrides it,
			   the scale rises as the waypoint gets closer or farther off course. An obstacle ahead
			   can raise it even with an override. */
			real turn_scale = 0.0f;
			if (steering_mode == _flight_steering_forward)
			{
				if (actor->turn_scale != 0.0f)
					turn_scale = actor->turn_scale;
				else
				{
					/* Weight the turn by inverse squared distance. */
					real planar_distance_squared = MAX(planar_distance * planar_distance, k_minimum_flight_turn_distance_squared);
					real turn_weight = settings->slowdown_radius * 0.5f;
					turn_weight = (turn_weight * turn_weight) / planar_distance_squared * 0.5f;
					real alignment = dot_product2d_stepwise(&planar_forward, &planar_direction);
					real forward_alignment = alignment > 0.0f ? alignment : 0.0f;
					turn_scale = (1.0f - forward_alignment) * 0.5f;
					turn_scale *= turn_weight;
					turn_scale *= 4.0f;
				}
				turn_scale = actor_flight_clamp(turn_scale, k_minimum_flight_turn_scale, 1.0f);
				if (!(turn_scale > turn_urgency))
					turn_scale = turn_urgency;
			}
			// This update checks the stationary mode but never selects it.
			else if (steering_mode == _flight_steering_stationary)
				turn_scale = 1.0f;

			vector3f const *up = &object->up;
			/* Forward flight uses the desired facing before the turn limit to set speed.
			   Hovering skips the facing and velocity adjustments in actor_get_path_speed_scale.
			   Both modes can still correct throttle for the object's velocity. */
			vector3f desired_facing = facing;
			if (steering_mode == _flight_steering_hover)
				actor_flight_choose_facing(actor_index, object_index, forward, &facing, &facing);
			else
				actor_flight_turn_toward(actor_index, object_index, forward, &facing, turn_scale, &facing);
			actor->flight_turn_scale = turn_scale;
			if (steering_mode == _flight_steering_stationary)
			{
				*is_blocked = false;
				actor->is_hovering = true;
			}
			else
			{
				// Hovering can use all three axes. Forward flight adds vertical throttle near the waypoint.
				real speed_scale = settings->maximum_throttle;
				vector2f planar_heading;
				planar_heading.xy = desired_facing.xy;
				normalize2d(&planar_heading.xy);
				// Path speed uses only the horizontal part of the world position.
				speed_scale *= actor_get_path_speed_scale(actor_index, object_index, (point2f const *)&position,
					&planar_direction, &planar_heading, &planar_forward, NULL, distance,
					steering_mode != _flight_steering_forward);
				actor_get_local_movement_direction(true, &direction, forward, &throttle);
				if (steering_mode == _flight_steering_forward)
				{
					actor->is_hovering = false;
					throttle.i = 1.0f;
					throttle.j = 0.0f;
					if (settings->slowdown_radius > planar_distance)
					{
						throttle.k *= MIN(1.0f, (settings->slowdown_radius - planar_distance) /
							(settings->slowdown_radius - half_slowdown_radius));
					}
					else
						throttle.k = 0.0f;
					*is_blocked = false;
				}
				if (speed_scale > speed_limit)
					speed_scale = speed_limit;
				vector3f_scale(&throttle, speed_scale, &throttle);

				// Correct each throttle axis for the difference between requested and actual speed.
				if (settings->full_throttle_speed > 0.0f)
				{
					/* Up crossed with forward gives the left axis. The cross product of up and forward is written out
					   to match the original's code. */
					real side_i = up->k * forward->j;
					side_i = up->j * forward->k - side_i;
					real side_j = up->i;
					side_j *= forward->k;
					side_j = up->k * actor->forward.i - side_j;
					real side_k = up->j;
					side_k *= actor->forward.i;
					side_k = up->i * forward->j - side_k;
					vector3f side;
					vector3f_assign(&side, side_i, side_j, side_k);
					vector3f frame_velocity =
					{
						dot3f(&object->linear_velocity, forward),
						dot3f(&object->linear_velocity, &side),
						dot3f(&object->linear_velocity, up)
					};
					real inverse_full_speed = 1.0f / settings->full_throttle_speed;
					real forward_delta = throttle.i - inverse_full_speed * frame_velocity.i;
					real side_delta = throttle.j - inverse_full_speed * frame_velocity.j;
					real up_delta = throttle.k - inverse_full_speed * frame_velocity.k;
					throttle.i = actor_flight_correct_throttle(throttle.i, forward_delta, settings);
					throttle.j = actor_flight_correct_throttle(throttle.j, side_delta, settings);
					throttle.k = actor_flight_correct_throttle(throttle.k, up_delta, settings);
				}

				// Apply the obstacle push and smooth the resulting controls across ticks.
				throttle.i += avoidance.i;
				throttle.j += avoidance.j;
				throttle.k += avoidance.k;
				actor_transform_movement_input(object_index, &facing, &throttle);
				vector3f previous;
				vector3f_scale(&throttle, 1.0f - settings->previous_throttle_weight, &throttle);
				vector3f_scale(&actor->previous_flight_throttle, settings->previous_throttle_weight, &previous);
				vector3f_add(&previous, &throttle, &throttle);
				throttle.i = actor_flight_clamp(throttle.i, -1.0f, 1.0f);
				throttle.j = actor_flight_clamp(throttle.j, -1.0f, 1.0f);
				throttle.k = actor_flight_clamp(throttle.k, -1.0f, 1.0f);
			}

			// Boost only when already moving along the path.
			if (actor->can_flight_boost && actor->is_moving && !unit_animation_blocks_new_action(object_index) &&
				distance > 0.0f && (steering_mode == _flight_steering_forward || steering_mode == _flight_steering_hover))
			{
				vector3f velocity;
				object_root_read_velocities(actor->unit_index, &velocity, NULL);
				if (vector3f_normalize_get_length(&velocity) > 0.0f && vectors_closely_aligned(&velocity, &direction))
					actor_set_boost(actor_index, true);
			}
			actor->flight_steering_mode = steering_mode;
		}
	}
	/* Reaching any nonfinal waypoint for a perch sets is_final_perch_approach for the next route. */
	if (*reached_waypoint && !is_last_waypoint && actor->goal_type == _goal_perch)
		actor->is_final_perch_approach = true;
	actor->flight_throttle = throttle;
	*movement_axis_out = _movement_axis_forward;
	*facing_out = facing;
	*throttle_out = throttle;
}
