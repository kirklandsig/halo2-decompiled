// @flags /O2 /arch:SSE /Gr
/* Steers vehicles that can strafe (move sideways) for the actors that drive them.
   Facing and throttle are set separately, so a vehicle can face one way and travel another.
   Start at actor_update_strafing_vehicle to see how the driver chooses between forward travel
   and strafing. On the first pass, the driver saves the previous yaw and forward throttle.
   steering_yaw holds the limited yaw. forward_throttle holds the last nonnegative forward
   demand before clamping and stays unchanged while strafing. */

#include "angles.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "slot_handler.h"
#include "path_obstacles_and_smoothing.h"
#include "vector_magnitudes.h"
#include "path.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include <math.h>
#include "actor_vehicle_strafing.h"
#include "vector_angle_and_perpendicular.h"
#include "simulation_entity_create.h"
#include "ai_path_locations.h"
#include "actor_path_maneuvers.h"
#include "actor_path_settings.h"
#include "actor_vehicle_turns.h"
#include "actor_state_and_controls.h"

enum
{
	_travel_strafe = 0,
	_travel_forward = 1
};

#define k_jump_traction_threshold 0.7f
#define k_recovery_up_threshold 0.8f
#define k_recovery_distance 3.0f
#define k_aim_projection_threshold 0.5
#define k_strafe_obstacle_radius 20.0f
#define k_minimum_forward_clearance 0.9f

// Limits a control input to the range -1 to 1.
__forceinline real actor_vehicle_clamp_input(real input)
{
	if (-1.0f > input)
		return -1.0f;
	return input > 1.0f ? 1.0f : input;
}

// Rotates a direction about a unit axis by an angle in radians.
__forceinline void actor_vehicle_rotate_direction(vector3f const *direction, vector3f const *axis, real angle, vector3f *result)
{
	// rotation_axis and axis refer to the same vector, as in the original calculation.
	vector3f const *rotation_axis = axis;
	real sine = (real)sin(angle);
	real cosine = (real)cos(angle);
	real axis_scale = (rotation_axis->i * direction->i + direction->j * axis->j + axis->k * direction->k) * (1.0f - cosine);
	vector3f cross;
	cross.j = rotation_axis->i * direction->k - axis->k * direction->i;
	cross.k = direction->i * axis->j - rotation_axis->i * direction->j;
	result->i = rotation_axis->i * axis_scale + cosine * direction->i - (axis->k * direction->j - axis->j * direction->k) * sine;
	result->j = cosine * direction->j + axis_scale * axis->j - cross.j * sine;
	result->k = axis->k * axis_scale + cosine * direction->k - cross.k * sine;
}

// Turns the facing toward the desired direction. yaw_offset is a correction in radians.
// The tag gives the yaw limit and maximum change per tick in degrees, defaulting to 90 and 360.
// The actor stores both yaw commands in radians. Only a positive scale multiplies the requested yaw.
// @retail 0x29c860
void actor_vehicle_turn_toward(long actor_index, long object_index, real yaw_offset, point2f const *current_facing,
	point2f const *desired_direction, vector3f *facing_out)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_vehicle_entry const *limits = actor_get_character_vehicle_entry(actor_index, object_get(object_index)->tag_index);
	// The angle and dot product routines take the two horizontal components as a vector2f.
	real desired_yaw = vector2f_signed_angle_between((vector2f const *)current_facing, (vector2f const *)desired_direction);
	desired_yaw += yaw_offset;
	if (limits->yaw_scale > 0.0f)
		desired_yaw *= limits->yaw_scale;
	real yaw_limit = limits->maximum_yaw > 0.0f ? limits->maximum_yaw * k_radians_per_degree : k_half_pi;
	if (-yaw_limit > desired_yaw)
		desired_yaw = -yaw_limit;
	else if (desired_yaw > yaw_limit)
		desired_yaw = yaw_limit;

	// Reuse yaw_offset for the change from the yaw command at the start of this tick.
	// Limit that change, then add the previous yaw back to get the new command.
	yaw_offset = desired_yaw - actor->previous_yaw;
	yaw_limit = k_radians_per_turn;
	if (limits->maximum_yaw_change > 0.0f)
		yaw_limit = limits->maximum_yaw_change * k_radians_per_degree;
	if (-yaw_limit > yaw_offset)
		yaw_offset = -yaw_limit;
	else if (yaw_offset > yaw_limit)
		yaw_offset = yaw_limit;
	yaw_offset += actor->previous_yaw;
	vector3f turned_direction;
	vector3f flat_facing = { current_facing->x, current_facing->y, 0.0f };
	actor_vehicle_rotate_direction(&flat_facing, g_real_math_up3d, yaw_offset, &turned_direction);
	actor->steering_yaw = yaw_offset;
	*facing_out = turned_direction;
}

// Turns toward the horizontal direction of the movement aim if valid, or else toward the actor's own
// forward direction.
// @retail 0x29cb10
void actor_vehicle_face_aim(long actor_index, long object_index, point2f const *current_facing, vector3f *facing_out)
{
	s_actor_view *actor = actor_get(actor_index);
	vector3f desired_direction;
	if (actor->movement_aiming_valid)
	{
		desired_direction = actor->movement_aiming_direction;
		desired_direction.k = 0.0f;
		if (vector3f_normalize_get_length(&desired_direction) != 0.0f)
			goto turn;
	}
	desired_direction = actor->forward;
turn:
	actor_vehicle_turn_toward(actor_index, object_index, 0.0f, current_facing, &desired_direction.xy, facing_out);
}

/* Express the horizontal movement in the vehicle's frame.
   Write the forward component in i, the left component in j and zero in k. */
__forceinline void planar_vector_in_forward_frame(vector3f const *vector, vector3f const *forward, vector3f *result)
{
	real vector_i = vector->i;
	real vector_j = vector->j;
	real forward_i = forward->i;
	real forward_j = forward->j;
	vector2f left = { -forward_j, forward_i };
	result->i = vector_j * forward_j + vector_i * forward_i;
	result->j = left.i * vector_i + vector_j * left.j;
	result->k = 0.0f;
}

// Flatten the direction onto the ground plane, normalize it and return its original horizontal length.
// Below 0.0001, leave the horizontal components unscaled and return zero.
__forceinline real actor_vehicle_normalize_heading(vector3f *heading)
{
	heading->k = 0.0f;
	return normalize3d(heading);
}

// Choose between driving forward and strafing toward the waypoint while turning.
// Strafe if the driver keeps a separate aim or comes within the distance set for a goal facing override.
// A forward turn with a clearance score below 0.9 also switches the driver to strafing.
// Arrival sets reached_waypoint. Steering can clear is_blocked. Both flags can retain their incoming values.
// The movement axis stays forward even when the throttle requests sideways travel.
// @retail 0x29cbb0
void actor_update_strafing_vehicle(long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked, bool *reached_waypoint, short pass)
{
	s_actor_view *actor = actor_get(actor_index);
	// The vehicle record adds traction and time in the air to the common object fields.
	s_vehicle_record *object = (s_vehicle_record *)object_get(object_index);
	long tag_index = object->definition_index;
	s_character_vehicle_entry const *settings = actor_get_character_vehicle_entry(actor_index, tag_index);
	bool should_jump = false;
	bool has_next_direction = false;
	bool is_last_waypoint = true;
	vector3f direction;
	actor->can_turn_freely = false;

	// Save the starting yaw and forward throttle so every pass uses the same limits on change.
	if (pass == k_first_steering_pass)
	{
		actor->previous_yaw = actor->steering_yaw;
		actor->previous_forward_throttle = actor->forward_throttle;
	}
	if (object->object_type == _object_kind_vehicle)
	{
		// Airborne vehicles request a jump and stop driving. Below 0.7 traction, grounded vehicles
		// also request a jump. If the up vector's vertical component is below 0.8, they try to
		// move three world units into the lean.
		if (object->airborne_ticks > 0)
		{
			should_jump = true;
			actor->is_moving = false;
		}
		else if (k_jump_traction_threshold > object->traction_fraction)
		{
			should_jump = true;
			if (k_recovery_up_threshold > object->up.k)
			{
				direction = object->up;
				direction.k = 0.0f;
				if (vector3f_normalize_get_length(&direction) > 0.0f)
				{
					actor->is_moving = true;
					// The caller passes &actor->path_direction as waypoint_offset, so the new
					// offset sets both the direction and distance for this steering pass.
					vector3f_scale(&direction, k_recovery_distance, &actor->path_direction);
				}
				else
					actor->is_moving = false;
			}
		}
	}

	// Project the heading and waypoint direction onto the ground.
	point3f position;
	object_get_world_position(object_index, &position);
	vector3f forward = actor->forward;
	if (actor_vehicle_normalize_heading(&forward) == 0.0f)
		forward = *g_real_math_forward3d;
	if (actor->requests_precise_facing)
		actor->requires_precise_facing = true;
	vector3f path_direction = *waypoint_offset;
	if (actor_vehicle_normalize_heading(&path_direction) == 0.0f)
		actor->is_moving = false;
	real distance = magnitude3d(waypoint_offset);
	vector3f throttle = *g_real_math_zero_vector3d;
	vector3f left = { -forward.j, forward.i, 0.0f };
	vector3f facing;
	copy_vector(&facing, &forward);
	if (!settings)
		actor->forward_throttle = 0.0f;
	else if (actor->is_moving && !actor->has_reached_waypoint)
	{
		vector3f next_direction;
		bool arrived = actor_has_reached_waypoint(actor_index, object_index, &position, distance,
			&is_last_waypoint, &has_next_direction, &next_direction);

		// At the waypoint the vehicle can still turn toward its aim.
		if (arrived)
		{
			actor->forward_throttle = 0.0f;
			actor_vehicle_face_aim(actor_index, object_index, &forward.xy, &facing);
			*reached_waypoint = true;
		}
		else
		{
			if (has_next_direction)
			{
				next_direction.k = 0.0f;
				if (vector3f_normalize_get_length(&next_direction) == 0.0f)
					has_next_direction = false;
			}
			real goal_facing_distance = settings->goal_facing_distance;
			bool use_aim_facing = actor->movement_aiming_valid;

			// Ignore aim when the horizontal waypoint offset projected onto the aim exceeds half the full distance.
			// For level travel and a horizontal aim this means an angle under 60 degrees.
			if (use_aim_facing && dot_product2d((vector2f const *)&actor->movement_aiming_direction,
				(vector2f const *)waypoint_offset) / distance > k_aim_projection_threshold)
				use_aim_facing = false;
			vector3f movement;
			short travel_mode;

			// Steer into the path or keep a separate facing and move in vehicle coordinates.
			if (!use_aim_facing && !(goal_facing_distance > distance && actor->has_facing_override))
			{
				facing = *waypoint_offset;
				facing.k = 0.0f;
				if (vector3f_normalize_get_length(&facing) == 0.0f)
					copy_vector(&facing, &actor->forward);
				travel_mode = _travel_forward;
			}
			else
			{
				direction = *waypoint_offset;
				travel_mode = _travel_strafe;
				if (use_aim_facing)
					facing = actor->movement_aiming_direction;
				else if (actor->has_facing_override)
					facing = actor->goal_facing;
				direction.k = 0.0f;
				facing.k = 0.0f;
				if (vector3f_normalize_get_length(&facing) == 0.0f)
					copy_vector(&facing, &actor->forward);
				if (vector3f_normalize_get_length(&direction) == 0.0f)
					direction = facing;
				planar_vector_in_forward_frame(&direction, &forward, &movement);
				vector3f_normalize_get_length(&movement);
			}

			// Use the same obstacles for the clearance test and the turn adjustment.
			s_obstacle_list obstacle_list;
			s_obstacle_list *obstacles = &obstacle_list;
			bool ignore_obstacles = actor->ignores_obstacles;
			if (ignore_obstacles)
				obstacles = NULL;
			else
			{
				s_path_settings path_settings;
				actor_build_path_settings(actor_index, &path_settings);
				obstacles->group_count = 0;
				obstacles->count = 0;
				obstacles->ignorable_count = 0;
				obstacles->destructible_count = 0;
				// The list initializer clears just the first short after the four counts.
				*(short *)obstacles->unknown08 = 0;
				obstacle_list_collect_nearby(actor_index, (bool)k_obstacle_collect_ignore, &path_settings,
					&obstacle_list, NULL, &position, k_strafe_obstacle_radius, waypoint_offset, NULL, object_index, NONE);
				real group_radius = settings->clearance_radius;
				obstacle_list_group(&obstacle_list, group_radius);
			}

			// Use the score even when the trace reports a clear turn. One blocked side alone
			// drops the score to 0.8, enough to switch to strafing and cancel boost.
			if (travel_mode == _travel_forward)
			{
				actor_update_path_location(actor_index);
				if (actor->has_cached_location && actor->path_location.sector_index != NONE)
				{
					s_actor_vehicle_turn turn;
					real turn_angle = vector2f_angle_between((vector2f *)&forward, (vector2f *)&path_direction);
					real left_component = dot_product2d((vector2f const *)&left, (vector2f const *)&path_direction);
					turn.uses_left_circle = left_component > 0.0f;
					turn.arc_angle = turn_angle;
					turn.ends_moving_away = false;
					turn.score = 1.0f;
					turn.has_previous_turn = true;
					real turn_radius = settings->turn_radius;
					actor_vehicle_is_turn_clear(actor_index, &turn, settings, &position, &forward, &left,
						turn_radius, obstacles);
					if (k_minimum_forward_clearance > turn.score)
					{
						travel_mode = _travel_strafe;
						planar_vector_in_forward_frame(&path_direction, &forward, &movement);
						vector3f_normalize_get_length(&movement);
						actor_set_boost(actor_index, false);
					}
				}
			}

			// When driving forward, anticipate the next segment or the requested final facing.
			real turn_adjustment = 0.0f;
			if (has_next_direction && travel_mode == _travel_forward)
			{
				long path_index = actor->path_index;
				// The waypoint offset is measured in bytes to match the original's code.
				// The turn uses just x and y of each position.
				long path_entry_byte_offset = path_index * (long)sizeof(s_actor_point_entry);
				turn_adjustment = actor_get_turn_adjustment(actor_index, object_index, (short)!is_last_waypoint,
					(point2f const *)((byte *)&actor->path_entries[0].point.point + path_entry_byte_offset),
					(point2f const *)&position, &next_direction.xy, obstacles);
			}
			actor_vehicle_turn_toward(actor_index, object_index, turn_adjustment,
				&forward.xy, &facing.xy, &facing);
			real throttle_scale = 1.0f;
			if (travel_mode == _travel_strafe)
				throttle = movement;
			else
			{
				// Correct for speed along the requested facing and limit throttle increases.
				real speed_scale = actor_get_path_speed_scale(actor_index, object_index, (point2f *)&position,
					(vector2f *)&path_direction, (vector2f *)&facing, (vector2f *)&forward,
					has_next_direction ? (vector2f *)&next_direction : NULL, distance, travel_mode != _travel_forward);
				real facing_speed = object->linear_velocity.k * facing.k;
				facing_speed += object->linear_velocity.j * facing.j;
				facing_speed += object->linear_velocity.i * facing.i;
				real full_throttle_speed = settings->full_throttle_speed;
				real correction_gain;
				if (full_throttle_speed > 0.0f)
					correction_gain = settings->correction_gain;
				else
				{
					correction_gain = k_default_throttle_correction_gain;
					full_throttle_speed = k_default_full_throttle_speed;
				}
				throttle_scale = (speed_scale - facing_speed / full_throttle_speed) * correction_gain + speed_scale;

				// Limit increases from the first pass. Braking can take effect immediately.
				if (throttle_scale > 0.0f && settings->maximum_throttle_increase > 0.0f)
				{
					real throttle_change = throttle_scale - actor->previous_forward_throttle;
					if (throttle_change > settings->maximum_throttle_increase)
						throttle_change = settings->maximum_throttle_increase;
					throttle_scale = actor->previous_forward_throttle + throttle_change;
				}

				// Save the nonnegative demand before applying the vehicle limit.
				real forward_throttle = 0.0f > throttle_scale ? 0.0f : throttle_scale;
				actor->forward_throttle = forward_throttle;
				if (-settings->maximum_throttle > throttle_scale)
					throttle_scale = -settings->maximum_throttle;
				else if (throttle_scale > settings->maximum_throttle)
					throttle_scale = settings->maximum_throttle;
				throttle.i = 1.0f;
			}

			// Strafing uses the projected direction at full scale. Clamp each input separately.
			throttle.i *= throttle_scale;
			throttle.j *= throttle_scale;
			throttle.k *= throttle_scale;
			throttle.i = actor_vehicle_clamp_input(throttle.i);
			throttle.j = actor_vehicle_clamp_input(throttle.j);
			throttle.k = actor_vehicle_clamp_input(throttle.k);
			*is_blocked = false;
			actor->travel_mode = travel_mode;
		}
	}
	else
	{
		actor->forward_throttle = 0.0f;
		actor_vehicle_face_aim(actor_index, object_index, &forward.xy, &facing);
	}

	// Even when strafing, keep the forward axis and send sideways motion through throttle.
	*movement_axis_out = _movement_axis_forward;
	copy_vector(facing_out, &facing);
	*throttle_out = throttle;
	if (*is_blocked || !actor->is_moving)
		actor_set_boost(actor_index, false);
	if (should_jump)
		actor_request_jump(actor_index);
}
