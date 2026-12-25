// @flags /O2 /Gr /arch:SSE
/* Flying actors use four rays to steer around obstacles, slow down and push away from nearby surfaces. */

#include "angles.h"
#include "collision_flags.h"
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_dispatch.h"
#include <math.h>
#include "normalize3d.h"
#include "vector_products.h"
#include "actor_flight_avoidance.h"
#include "collision_queries.h"
#include "render_light_setup.h"
#include "biped_lunge_and_ragdoll.h"
#include "layout_checks.h"

/* The character's vehicle settings give the maximum turn angle in degrees. */
struct s_actor_flight_avoidance_settings
{
	byte field_0[0x14];
	real clearance_radius;
	byte field_18[0x18];
	real maximum_turn_angle;
	byte field_34[0x14];
	real lookahead_distance;
};

struct s_collision_test_result
{
	long field_0;
	real hit_fraction;
	byte field_8[0x24 - 8];
	short hit_material_index;
	byte field_26[0x4c - 0x26];
	long field_4c[3];
	byte field_58[2];
	short field_5a;
};
CHECK_SIZE(s_collision_test_result, 0x5c);

extern real const g_real_math_highest_float;

PRIVATE __forceinline real actor_flight_clamp_value(real value, real minimum, real maximum)
{
	if (minimum > value)
		value = minimum;
	else if (value > maximum)
		value = maximum;
	return value;
}

// Turn strength starts at zero at the look-ahead distance and grows with the square root
// of the fraction of that distance blocked by the obstacle.
PRIVATE __forceinline real actor_flight_compute_avoidance_angle(real hit_distance, real lookahead, real maximum_angle, real *strength_out)
{
	*strength_out = (real)sqrt((double)(0.0f > 1.0f - hit_distance / lookahead ? 0.0f : 1.0f - hit_distance / lookahead));
	return actor_flight_clamp_value(maximum_angle * *strength_out, 0.0f, maximum_angle);
}

// Turns the direction in place about a unit axis.
PRIVATE __forceinline void actor_flight_rotate_direction(vector3f *direction, vector3f const *axis, real angle)
{
	real s = (real)sin(angle);
	real c = (real)cos(angle);
	rotate_direction(direction, axis, s, c);
}

// With uses_object_axes, the rays follow the object's facing and hits turn direction.
// Otherwise the rays follow direction and leave it unchanged. Both modes give the push in object space.
// The function returns false without turning if clearance falls below a tenth of the look-ahead distance.
// @retail 0x2922b0
bool __stdcall actor_flight_avoid_obstacles(long actor_index, long object_index, vector3f *direction,
	vector3f *avoidance_out, real *speed_scale_out, real *urgency_out, bool uses_object_axes)
{
	bool has_room = true;
	s_slot_object_view *object = (s_slot_object_view *)OBJECT_DATUM_AT(object_index);
	s_actor_flight_avoidance_settings const *settings = (s_actor_flight_avoidance_settings const *)actor_get_character_vehicle_entry(actor_index, object->tag_index);
	vector3f steered_direction = *direction;
	real nearest_distance = g_real_math_highest_float;
	*urgency_out = 0.0f;
	bool is_ray_blocked[4] = { false, false, false, false };
	point3f ray_origins[4];
	/* Without a positive look-ahead distance, only urgency_out changes. */
	if (settings->lookahead_distance > 0.0f)
	{
		real lookahead = settings->lookahead_distance;
		avoidance_out->i = 0.0f;
		avoidance_out->j = 0.0f;
		avoidance_out->k = 0.0f;
		vector3f ray_forward;
		vector3f ray_up;
		vector3f left_axis;
		vector3f const *first_axis;
		vector3f const *second_axis;
		if (uses_object_axes)
		{
			first_axis = &object->forward;
			second_axis = (vector3f const *)((byte *)object + 0x7c);
			cross3f_staged(second_axis, first_axis, &left_axis);
		}
		else
		{
			ray_forward = *direction;
			if (vector3f_normalize_get_length(&ray_forward) == 0.0f) ray_forward = *g_real_math_forward3d;
			cross3f_staged(g_real_math_up3d, &ray_forward, &left_axis);
			if (vector3f_normalize_get_length(&left_axis) == 0.0f) left_axis = *g_real_math_left3d;
			cross3f_staged(&ray_forward, &left_axis, &ray_up);
			if (vector3f_normalize_get_length(&ray_up) == 0.0f) ray_up = *g_real_math_up3d;
			first_axis = &ray_forward;
			second_axis = &ray_up;
		}
		point3f center = object->bounds_center;
		*speed_scale_out = 1.0f;
		/* The rays start one clearance radius above, left of, below and right of the center, in that order. */
		vector3f_add_scaled((vector3f const *)&center, second_axis, settings->clearance_radius, (vector3f *)&ray_origins[0]);
		vector3f_add_scaled((vector3f const *)&center, &left_axis, settings->clearance_radius, (vector3f *)&ray_origins[1]);
		vector3f_add_scaled((vector3f const *)&center, second_axis, -settings->clearance_radius, (vector3f *)&ray_origins[2]);
		vector3f_add_scaled((vector3f const *)&center, &left_axis, -settings->clearance_radius, (vector3f *)&ray_origins[3]);
		real ray_length = settings->clearance_radius + lookahead;
		real ray_lengths[4] = { ray_length, ray_length, ray_length, ray_length };
		real hit_distances[4];
		s_collision_test_result collision;
		collision.hit_material_index = NONE;
		real hit_distance;
		long ray_index = 0;
		long remaining = 4;
		do
		{
			/* Hit distances exclude the extra radius at the front. */
			vector3f ray_vector;
			vector3f_scale(first_axis, ray_lengths[ray_index], &ray_vector);
			if (collision_trace_line(k_collision_path_clearance_mask, &ray_origins[ray_index], &ray_vector, object_index, NONE, &collision))
			{
				hit_distance = ray_lengths[ray_index] * collision.hit_fraction - settings->clearance_radius;
				if (0.1f > hit_distance / lookahead)
				{
					hit_distance = lookahead * 0.1f;
					has_room = false;
				}
				hit_distances[ray_index] = hit_distance;
				is_ray_blocked[ray_index] = true;
				if (nearest_distance > hit_distance) nearest_distance = hit_distance;
			}
			++ray_index;
		} while (--remaining);
		if (has_room)
		{
			real yaw_turn = 0.0f;
			real pitch_turn = 0.0f;
			/* A nonpositive limit allows a quarter turn. */
			real maximum_angle = settings->maximum_turn_angle > 0.0f ? settings->maximum_turn_angle * k_radians_per_degree : k_half_pi;
			if (g_real_math_highest_float > nearest_distance)
			{
				/* At a tenth of the look-ahead distance, speed scales to 0.37 and urgency reaches 0.9.
				   Closer hits skip this calculation and leave speed at 1 and urgency at 0. */
				real ratio = nearest_distance / lookahead;
				*speed_scale_out = (1.0f / lookahead) * nearest_distance * 0.7f + 0.3f;
				real clamped = actor_flight_clamp_value(ratio, 0.0f, 1.0f);
				*urgency_out = 1.0f - clamped;
			}
			if (is_ray_blocked[0])
			{
				/* The first two strengths reuse distance variables to match the original's code. */
				pitch_turn = actor_flight_compute_avoidance_angle(hit_distances[0], lookahead, maximum_angle, &ray_length);
				avoidance_out->k -= ray_length;
			}
			if (is_ray_blocked[1])
			{
				yaw_turn = -actor_flight_compute_avoidance_angle(hit_distances[1], lookahead, maximum_angle, &hit_distance);
				avoidance_out->j -= hit_distance;
			}
			if (is_ray_blocked[2])
			{
				real root;
				pitch_turn -= actor_flight_compute_avoidance_angle(hit_distances[2], lookahead, maximum_angle, &root);
				avoidance_out->k += root;
			}
			if (is_ray_blocked[3])
			{
				real root;
				yaw_turn += actor_flight_compute_avoidance_angle(hit_distances[3], lookahead, maximum_angle, &root);
				avoidance_out->j += root;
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
			/* For the object frame the first axis is up and the second is forward. */
			second_axis = &object->forward;
			first_axis = (vector3f const *)((byte *)object + 0x7c);
			cross3f_staged(first_axis, second_axis, &object_left);
			vector3f_assign(avoidance_out,
				object->forward.i * world_avoidance.i + object->forward.j * world_avoidance.j + object->forward.k * world_avoidance.k,
				object_left.i * world_avoidance.i + object_left.j * world_avoidance.j + object_left.k * world_avoidance.k,
				((vector3f const *)((byte *)object + 0x7c))->i * world_avoidance.i +
					((vector3f const *)((byte *)object + 0x7c))->j * world_avoidance.j +
					((vector3f const *)((byte *)object + 0x7c))->k * world_avoidance.k);
		}
		return has_room;
	}
	return true;
}
