// @flags /O2 /Gr /arch:SSE
/* Flying vehicles without strafing steer toward the next waypoint and keep flying on arrival.
   actor_flight_movement.cpp handles flying vehicles that can strafe. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
#include "point2f_normalize.h"
#include "actor_forward_flight.h"
#include "actor_path_maneuvers.h"
#include "simulation_entity_create.h"
#include "actor_flight_avoidance.h"
#include "actor_flight_turning.h"
#include "ai_path_locations.h"
#include "bitstream_vectors.h"
#include "value_limits.h"

#define k_forward_flight_lookahead 2.0f

PRIVATE __forceinline real vector3f_length_or_zero(vector3f vector)
{
	real length = (real)sqrt(vector.i * vector.i + vector.j * vector.j + vector.k * vector.k);
	if (fabs(length) < k_real_epsilon)
		length = 0.0f;
	return length;
}

PRIVATE inline real dot_product2d_components(vector2f const *direction, real forward_i, real forward_j)
{
	real dot = direction->i * forward_i;
	dot += direction->j * forward_j;
	return dot;
}

// Steers the vehicle toward the next waypoint and adjusts throttle to the path speed.
// When idle or at a waypoint, the vehicle replaces path_offset with a vector straight ahead.
// The caller can steer again in the same tick after advancing to another waypoint.
// Pass 0 saves the previous tick's turn angles and throttle for all passes.
// Without vehicle settings, is_blocked and reached_waypoint stay unchanged.
// @retail 0x29ab90
void __stdcall actor_update_forward_flight(long actor_index, long object_index, vector3f *path_offset,
	vector3f *facing_out, short *movement_axis_out, vector3f *throttle_out, bool *is_blocked, bool *reached_waypoint, short pass)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *object = object_get(object_index);
	s_character_vehicle_entry const *settings = actor_get_character_vehicle_entry(actor_index, object->tag_index);
	actor->can_turn_freely = false;
	if (!pass)
	{
		actor->previous_flight_yaw = actor->flight_yaw;
		actor->previous_flight_pitch = actor->flight_pitch;
		actor->previous_flight_throttle = actor->flight_throttle;
	}
	if (actor->vehicle_index == NONE)
		actor->animation_mode = actor_choose_animation_mode(actor_index);
	vector3f const *current_facing = &actor->forward;
	vector3f facing = *current_facing;
	vector3f throttle = *g_real_math_zero_vector3d;
	vector3f avoidance = *g_real_math_zero_vector3d;
	point3f position;
	object_get_world_position(object_index, &position);
	real distance = vector3f_length_or_zero(*path_offset);
	if (settings)
	{
		if (!actor->is_moving || *reached_waypoint)
			vector3f_scale(current_facing, k_forward_flight_lookahead, path_offset);
		bool is_last_waypoint;
		bool has_next_direction;
		vector3f next_direction;
		if (actor_has_reached_waypoint(actor_index, object_index, &position, distance,
			&is_last_waypoint, &has_next_direction, &next_direction))
		{
			*reached_waypoint = true;
			vector3f_scale(current_facing, k_forward_flight_lookahead, path_offset);
		}

		// Speed control uses the original planar course even when steering around obstacles.
		actor_update_path_location(actor_index);
		vector2f planar_direction;
		planar_direction.xy = path_offset->xy;
		real planar_distance = planar_normalize(&planar_direction.xy);
		vector2f planar_forward;
		planar_forward.xy = current_facing->xy;
		planar_normalize(&planar_forward.xy);
		facing = *path_offset;
		real speed_limit = 1.0f;
		real turn_urgency;
		// A failed clearance test cannot switch this vehicle to hovering.
		actor_flight_avoid_obstacles(actor_index, object_index, &facing, &avoidance, &speed_limit, &turn_urgency, true);
		if (vector3f_normalize_get_length(&facing) == 0.0f)
			facing = *current_facing;

		// When a turn starts or tightens, the greater of the path turn scale and the avoidance
		// urgency multiplies the limit on the change in yaw and pitch per tick.
		real minimum_turn_scale = k_minimum_flight_turn_scale;
		real turn_scale;
		if (actor->turn_scale != 0.0f)
			turn_scale = actor->turn_scale;
		else
		{
			/* The turn scale falls with squared horizontal distance. The divisor stays at least 0.001,
			   and points behind the vehicle count as a right angle to its heading. */
			real distance_divisor = k_minimum_flight_turn_distance_squared;
			real distance_squared = planar_distance * planar_distance;
			if (distance_squared > distance_divisor)
				distance_divisor = distance_squared;
			real turn_weight = settings->slowdown_radius * 0.5f;
			turn_weight *= turn_weight;
			turn_weight /= distance_divisor;
			turn_weight *= 0.5f;
			real alignment = dot_product2d_components(&planar_direction, planar_forward.i, planar_forward.j);
			real forward_alignment = alignment > 0.0f ? alignment : 0.0f;
			turn_scale = (1.0f - forward_alignment) * 0.5f;
			turn_scale = turn_scale * turn_weight * 4.0f;
		}
		if (settings->minimum_flight_turn_scale > minimum_turn_scale)
			minimum_turn_scale = settings->minimum_flight_turn_scale;
		turn_scale = PIN(turn_scale, minimum_turn_scale, 1.0f);
		if (!(turn_scale > turn_urgency))
			turn_scale = turn_urgency;
		vector3f desired_direction = facing;
		actor_flight_turn_toward(actor_index, object_index, current_facing, &facing, turn_scale, &facing);
		actor->flight_turn_scale = turn_scale;

		real speed_scale = settings->maximum_throttle;
		/* The speed calculation uses the horizontal heading after avoidance but before the turn limit. */
		vector2f planar_heading;
		planar_heading.xy = desired_direction.xy;
		planar_normalize(&planar_heading.xy);
		speed_scale *= actor_get_path_speed_scale(actor_index, object_index, (point2f const *)&position,
			&planar_direction, &planar_heading, &planar_forward, NULL, distance, false);
		*is_blocked = false;
		if (speed_scale > speed_limit)
			speed_scale = speed_limit;
		vector3f_scale(&g_matrix4x3_identity_transform.forward, speed_scale, &throttle);
		if (settings->full_throttle_speed > 0.0f)
		{
			vector3f const *object_velocity = &object->velocity;
			/* Compare throttle with forward speed as a fraction of full speed. The correction uses
			   the square root of the absolute error and keeps its sign. */
			real forward_speed = object_velocity->k * current_facing->k +
				object_velocity->j * current_facing->j + object_velocity->i * current_facing->i;
			real throttle_error = throttle.i - forward_speed / settings->full_throttle_speed;
			long error_sign = throttle_error < 0.0f ? -1 : 1;
			throttle.i = (real)(sqrt(fabs((double)throttle_error)) * settings->correction_gain * error_sign + throttle.i);
		}

		// Add the obstacle push before blending with the previous tick.
		vector3f_add(&throttle, &avoidance, &throttle);
		vector3f previous;
		vector3f_scale(&throttle, 1.0f - settings->previous_throttle_weight, &throttle);
		vector3f_scale(&actor->previous_flight_throttle, settings->previous_throttle_weight, &previous);
		vector3f_add(&previous, &throttle, &throttle);
		throttle.i = PIN(throttle.i, -1.0f, 1.0f);
		throttle.j = PIN(throttle.j, -1.0f, 1.0f);
		throttle.k = PIN(throttle.k, -1.0f, 1.0f);
		actor->flight_steering_mode = NONE;
	}
	actor->flight_throttle = throttle;
	*movement_axis_out = _movement_axis_forward;
	*facing_out = facing;
	*throttle_out = throttle;
}
