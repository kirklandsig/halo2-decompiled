// @flags /O2 /Gr /arch:SSE
/* Flying actors use four rays to steer around obstacles, slow down and push away from nearby surfaces. */

#include "angles.h"
#include "collision_flags.h"
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_datum.h"
#include <math.h>
#include "normalize3d.h"
#include "vector_products.h"
#include "actor_flight_avoidance.h"
#include "collision_queries.h"
#include "vector_magnitudes.h"
#include "biped_lunge_and_ragdoll.h"
#include "collision_result.h"

enum
{
	_flight_ray_above = 0,
	_flight_ray_left,
	_flight_ray_below,
	_flight_ray_right,
	k_flight_ray_count
};

#define k_minimum_clearance_fraction 0.1f
#define k_clearance_speed_scale 0.7f
#define k_clearance_speed_base 0.3f

extern real const g_real_math_highest_float;

PRIVATE __forceinline real actor_flight_clamp_value(real value, real minimum, real maximum)
{
	if (minimum > value)
		value = minimum;
	else if (value > maximum)
		value = maximum;
	return value;
}

// Returns the turn angle for one ray and writes the strength of the push away from the obstacle.
// The strength starts at zero at the look-ahead distance and grows with the square root
// of the fraction of that distance blocked by the obstacle. The angle cannot exceed maximum_angle.
PRIVATE __forceinline real actor_flight_compute_avoidance_angle(real hit_distance, real lookahead,
	real maximum_angle, real *strength_out)
{
	*strength_out = (real)sqrt((double)(0.0f > 1.0f - hit_distance / lookahead ? 0.0f : 1.0f - hit_distance / lookahead));
	return actor_flight_clamp_value(maximum_angle * *strength_out, 0.0f, maximum_angle);
}

// Turns the direction in place about a unit axis.
PRIVATE __forceinline void actor_flight_rotate_direction(vector3f *direction, vector3f const *axis, real angle)
{
	real sine = (real)sin(angle);
	real cosine = (real)cos(angle);
	rotate_direction(direction, axis, sine, cosine);
}

// Checks clearance ahead and returns true if the actor has room to continue or the lookahead is disabled.
// The object's vehicle settings determine the push, speed scale and turn urgency.
// Turn urgency rises from 0 to 0.9 as clearance falls to a tenth of the lookahead distance.
// Less clearance leaves urgency at zero. In forward flight the callers use urgency as the lowest turn scale.
// A nearby obstacle can therefore let the actor start or tighten a turn more quickly.
// Only uses_object_axes lets hits turn direction. Both modes give the push in object space.
// Too little clearance returns false with no turn or push so actor_update_flight_movement can switch to hovering.
// @retail 0x2922b0
bool __stdcall actor_flight_avoid_obstacles(long actor_index, long object_index, vector3f *direction,
	vector3f *avoidance_out, real *speed_scale_out, real *urgency_out, bool uses_object_axes)
{
	bool has_room = true;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_character_vehicle_entry const *settings = actor_get_character_vehicle_entry(actor_index, object->definition_index);
	vector3f steered_direction = *direction;
	real nearest_distance = g_real_math_highest_float;
	*urgency_out = 0.0f;
	bool is_ray_blocked[k_flight_ray_count] = { false, false, false, false };
	point3f ray_origins[k_flight_ray_count];
	/* Without a positive look-ahead distance, only urgency_out changes. */
	if (settings->lookahead_distance > 0.0f)
	{
		real lookahead = settings->lookahead_distance;
		avoidance_out->i = 0.0f;
		avoidance_out->j = 0.0f;
		avoidance_out->k = 0.0f;

		// Build the ray frame from the object or the requested direction of travel.
		vector3f ray_forward;
		vector3f ray_up;
		vector3f left_axis;
		vector3f const *first_axis;
		vector3f const *second_axis;
		if (uses_object_axes)
		{
			first_axis = &object->forward;
			second_axis = &object->up;
			cross3f_staged(second_axis, first_axis, &left_axis);
		}
		else
		{
			ray_forward = *direction;
			if (vector3f_normalize_get_length(&ray_forward) == 0.0f)
				ray_forward = *g_real_math_forward3d;
			cross3f_staged(g_real_math_up3d, &ray_forward, &left_axis);
			if (vector3f_normalize_get_length(&left_axis) == 0.0f)
				left_axis = *g_real_math_left3d;
			cross3f_staged(&ray_forward, &left_axis, &ray_up);
			if (vector3f_normalize_get_length(&ray_up) == 0.0f)
				ray_up = *g_real_math_up3d;
			first_axis = &ray_forward;
			second_axis = &ray_up;
		}

		point3f center = object->bounds_center;
		*speed_scale_out = 1.0f;
		// Sample the rim of the clearance circle. The vector sums treat points as offsets from the origin.
		vector3f_add_scaled((vector3f const *)&center, second_axis, settings->clearance_radius,
			(vector3f *)&ray_origins[_flight_ray_above]);
		vector3f_add_scaled((vector3f const *)&center, &left_axis, settings->clearance_radius,
			(vector3f *)&ray_origins[_flight_ray_left]);
		vector3f_add_scaled((vector3f const *)&center, second_axis, -settings->clearance_radius,
			(vector3f *)&ray_origins[_flight_ray_below]);
		vector3f_add_scaled((vector3f const *)&center, &left_axis, -settings->clearance_radius,
			(vector3f *)&ray_origins[_flight_ray_right]);

		// Trace past the front of the object and measure the remaining clearance.
		real ray_length = settings->clearance_radius + lookahead;
		real ray_lengths[k_flight_ray_count] = { ray_length, ray_length, ray_length, ray_length };
		real hit_distances[k_flight_ray_count];
		s_collision_test_result collision;
		collision.material_type = NONE;
		real hit_distance;
		long ray_index = 0;
		long remaining = k_flight_ray_count;
		do
		{
			vector3f ray_vector;
			vector3f_scale(first_axis, ray_lengths[ray_index], &ray_vector);
			if (collision_trace_line(k_collision_path_clearance_mask, &ray_origins[ray_index],
				&ray_vector, object_index, NONE, &collision))
			{
				hit_distance = ray_lengths[ray_index] * collision.t - settings->clearance_radius;
				if (k_minimum_clearance_fraction > hit_distance / lookahead)
				{
					hit_distance = lookahead * k_minimum_clearance_fraction;
					has_room = false;
				}
				hit_distances[ray_index] = hit_distance;
				is_ray_blocked[ray_index] = true;
				if (nearest_distance > hit_distance)
					nearest_distance = hit_distance;
			}
			++ray_index;
		} while (--remaining);

		// The nearest hit sets speed and urgency. Opposite rays push in opposite directions.
		if (has_room)
		{
			real yaw_turn = 0.0f;
			real pitch_turn = 0.0f;
			// maximum_yaw is in degrees and limits both pitch and yaw. The default is a quarter turn.
			real maximum_angle = settings->maximum_yaw > 0.0f ? settings->maximum_yaw * k_radians_per_degree : k_half_pi;
			if (g_real_math_highest_float > nearest_distance)
			{
				/* At a tenth of the look-ahead distance, speed scales to 0.37 and urgency reaches 0.9.
				   Closer hits skip this calculation and leave speed at 1 and urgency at 0. */
				real clearance_fraction = nearest_distance / lookahead;
				*speed_scale_out = (1.0f / lookahead) * nearest_distance * k_clearance_speed_scale + k_clearance_speed_base;
				real clamped_fraction = actor_flight_clamp_value(clearance_fraction, 0.0f, 1.0f);
				*urgency_out = 1.0f - clamped_fraction;
			}

			if (is_ray_blocked[_flight_ray_above])
			{
				// The first two strengths reuse distance variables to match the original's code. They now hold push
				// strengths.
				pitch_turn = actor_flight_compute_avoidance_angle(hit_distances[_flight_ray_above],
					lookahead, maximum_angle, &ray_length);
				avoidance_out->k -= ray_length;
			}
			if (is_ray_blocked[_flight_ray_left])
			{
				yaw_turn = -actor_flight_compute_avoidance_angle(hit_distances[_flight_ray_left],
					lookahead, maximum_angle, &hit_distance);
				avoidance_out->j -= hit_distance;
			}
			if (is_ray_blocked[_flight_ray_below])
			{
				real strength;
				pitch_turn -= actor_flight_compute_avoidance_angle(hit_distances[_flight_ray_below],
					lookahead, maximum_angle, &strength);
				avoidance_out->k += strength;
			}
			if (is_ray_blocked[_flight_ray_right])
			{
				real strength;
				yaw_turn += actor_flight_compute_avoidance_angle(hit_distances[_flight_ray_right],
					lookahead, maximum_angle, &strength);
				avoidance_out->j += strength;
			}
			actor_flight_rotate_direction(&steered_direction, &left_axis, pitch_turn);
			actor_flight_rotate_direction(&steered_direction, second_axis, yaw_turn);
		}
		if (uses_object_axes)
			*direction = steered_direction;
		else
		{
			/* Convert the push to world space before projecting it onto the object's axes. */
			vector3f world_avoidance;
			vector3f_scale(first_axis, avoidance_out->i, &world_avoidance);
			vector3f_add_scaled(&world_avoidance, &left_axis, avoidance_out->j, &world_avoidance);
			real up_scale = avoidance_out->k;
			vector3f up_part;
			up_part.i = second_axis->i * up_scale;
			up_part.j = second_axis->j * up_scale;
			up_part.k = second_axis->k * up_scale;
			vector3f_add(&world_avoidance, &up_part, &world_avoidance);
			vector3f object_left;
			// Reuse the axis pointers in reverse order for the object frame.
			second_axis = &object->forward;
			first_axis = &object->up;
			cross3f_staged(first_axis, second_axis, &object_left);
			vector3f_assign(avoidance_out,
				object->forward.i * world_avoidance.i + object->forward.j * world_avoidance.j + object->forward.k * world_avoidance.k,
				object_left.i * world_avoidance.i + object_left.j * world_avoidance.j + object_left.k * world_avoidance.k,
				object->up.i * world_avoidance.i +
					object->up.j * world_avoidance.j +
					object->up.k * world_avoidance.k);
		}
		return has_room;
	}
	return true;
}
