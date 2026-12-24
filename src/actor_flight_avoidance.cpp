// @flags /O2 /Gr /arch:SSE
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_dispatch.h"
#include <math.h>
#include "normalize3d.h"
#include "vector_products.h"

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
typedef char assert_collision_result_2922b0_size[(sizeof(s_collision_test_result) == 0x5c) ? 1 : -1];

bool __stdcall collision_trace_line(long arg_0, point3f const *arg_1, vector3f const *arg_2,
	long arg_3, long arg_4, s_collision_test_result *arg_5);
real vector3f_normalize_get_length(vector3f *arg_0);
extern real const g_44aed4;

PRIVATE __forceinline real actor_flight_clamp_value(real arg_0, real arg_1, real arg_2)
{
	if (arg_1 > arg_0)
		arg_0 = arg_1;
	else if (arg_0 > arg_2)
		arg_0 = arg_2;
	return arg_0;
}
PRIVATE __forceinline real actor_flight_compute_avoidance_angle(real arg_0, real arg_1, real arg_2, real *arg_3)
{
	*arg_3 = (real)sqrt((double)(0.0f > 1.0f - arg_0 / arg_1 ? 0.0f : 1.0f - arg_0 / arg_1));
	return actor_flight_clamp_value(arg_2 * *arg_3, 0.0f, arg_2);
}
/* arg_0 turned about the unit axis arg_1 by the angle arg_2 in place */
void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine); /* forced inline in src/biped_lunge_and_ragdoll.cpp */
PRIVATE __forceinline void actor_flight_rotate_direction(vector3f *arg_0, vector3f const *arg_1, real arg_2)
{
	real s = (real)sin(arg_2);
	real c = (real)cos(arg_2);
	rotate_direction(arg_0, arg_1, s, c);
}

// All four rays go through actor_flight_compute_avoidance_angle, which multiplies by the root it has just written out. The first two write it
// into the ray length and the hit distance, the last two into a local of their own: that is what gives retail's
// `angle * root` on the first two and `root * angle` on the last two, and retail's stack slots.
// @retail 0x2922b0
bool __stdcall actor_flight_avoid_obstacles(long arg_0, long arg_1, vector3f *arg_2,
	vector3f *arg_3, real *arg_4, real *arg_5, bool arg_6)
{
	bool local_0 = true;
	s_slot_object_view *local_1 = (s_slot_object_view *)OBJECT_DATUM_GET(arg_1);
	s_actor_flight_avoidance_settings const *local_2 = (s_actor_flight_avoidance_settings const *)actor_get_character_vehicle_entry(arg_0, local_1->tag_index);
	vector3f local_3 = *arg_2;
	real local_4 = g_44aed4;
	*arg_5 = 0.0f;
	bool local_5[4] = { false, false, false, false };
	point3f local_13[4];
	if (local_2->lookahead_distance > 0.0f)
	{
		real local_6 = local_2->lookahead_distance;
		arg_3->i = 0.0f;
		arg_3->j = 0.0f;
		arg_3->k = 0.0f;
		vector3f local_7;
		vector3f local_8;
		vector3f local_9;
		vector3f const *local_10;
		vector3f const *local_11;
		if (arg_6)
		{
			local_10 = &local_1->forward;
			local_11 = (vector3f const *)((byte *)local_1 + 0x7c);
			cross3f_staged(local_11, local_10, &local_9);
		}
		else
		{
			local_7 = *arg_2;
			if (vector3f_normalize_get_length(&local_7) == 0.0f) local_7 = *g_real_math_forward3d;
			cross3f_staged(g_real_math_up3d, &local_7, &local_9);
			if (vector3f_normalize_get_length(&local_9) == 0.0f) local_9 = *g_real_math_left3d;
			cross3f_staged(&local_7, &local_9, &local_8);
			if (vector3f_normalize_get_length(&local_8) == 0.0f) local_8 = *g_real_math_up3d;
			local_10 = &local_7;
			local_11 = &local_8;
		}
		point3f local_12 = local_1->bounds_center;
		*arg_4 = 1.0f;
		vector3f_add_scaled((vector3f const *)&local_12, local_11, local_2->clearance_radius, (vector3f *)&local_13[0]);
		vector3f_add_scaled((vector3f const *)&local_12, &local_9, local_2->clearance_radius, (vector3f *)&local_13[1]);
		vector3f_add_scaled((vector3f const *)&local_12, local_11, -local_2->clearance_radius, (vector3f *)&local_13[2]);
		vector3f_add_scaled((vector3f const *)&local_12, &local_9, -local_2->clearance_radius, (vector3f *)&local_13[3]);
		real ray_length = local_2->clearance_radius + local_6;
		real local_14[4] = { ray_length, ray_length, ray_length, ray_length };
		real local_15[4];
		s_collision_test_result local_16;
		local_16.hit_material_index = NONE;
		real hit_distance;
		long local_17 = 0;
		long remaining = 4;
		do
		{
			vector3f local_18;
			vector3f_scale(local_10, local_14[local_17], &local_18);
			if (collision_trace_line(0x1808c2d, &local_13[local_17], &local_18, arg_1, NONE, &local_16))
			{
				hit_distance = local_14[local_17] * local_16.hit_fraction - local_2->clearance_radius;
				if (0.1f > hit_distance / local_6)
				{
					hit_distance = local_6 * 0.1f;
					local_0 = false;
				}
				local_15[local_17] = hit_distance;
				local_5[local_17] = true;
				if (local_4 > hit_distance) local_4 = hit_distance;
			}
			++local_17;
		} while (--remaining);
		if (local_0)
		{
			real local_18 = 0.0f;
			real local_17 = 0.0f;
			real local_19 = local_2->maximum_turn_angle > 0.0f ? local_2->maximum_turn_angle * 0.01745329238474369f : 1.5707963705062866f;
			if (g_44aed4 > local_4)
			{
				real ratio = local_4 / local_6;
				*arg_4 = (1.0f / local_6) * local_4 * 0.7f + 0.3f;
				real clamped = actor_flight_clamp_value(ratio, 0.0f, 1.0f);
				*arg_5 = 1.0f - clamped;
			}
			if (local_5[0])
			{
				local_17 = actor_flight_compute_avoidance_angle(local_15[0], local_6, local_19, &ray_length);
				arg_3->k -= ray_length;
			}
			if (local_5[1])
			{
				local_18 = -actor_flight_compute_avoidance_angle(local_15[1], local_6, local_19, &hit_distance);
				arg_3->j -= hit_distance;
			}
			if (local_5[2])
			{
				real root;
				local_17 -= actor_flight_compute_avoidance_angle(local_15[2], local_6, local_19, &root);
				arg_3->k += root;
			}
			if (local_5[3])
			{
				real root;
				local_18 += actor_flight_compute_avoidance_angle(local_15[3], local_6, local_19, &root);
				arg_3->j += root;
			}
			actor_flight_rotate_direction(&local_3, &local_9, local_17);
			actor_flight_rotate_direction(&local_3, local_11, local_18);
		}
		if (arg_6)
			*arg_2 = local_3;
		else
		{
			vector3f local_17;
			vector3f_scale(local_10, arg_3->i, &local_17);
			vector3f_add_scaled(&local_17, &local_9, arg_3->j, &local_17);
			real up_scale = arg_3->k;
			vector3f up_part;
			up_part.i = local_11->i * up_scale;
			up_part.j = local_11->j * up_scale;
			up_part.k = local_11->k * up_scale;
			vector3f_add(&local_17, &up_part, &local_17);
			vector3f local_18;
			local_11 = &local_1->forward;
			local_10 = (vector3f const *)((byte *)local_1 + 0x7c);
			cross3f_staged(local_10, local_11, &local_18);
			vector3f_assign(arg_3,
				local_1->forward.i * local_17.i + local_1->forward.j * local_17.j + local_1->forward.k * local_17.k,
				local_18.i * local_17.i + local_18.j * local_17.j + local_18.k * local_17.k,
				((vector3f const *)((byte *)local_1 + 0x7c))->i * local_17.i +
					((vector3f const *)((byte *)local_1 + 0x7c))->j * local_17.j +
					((vector3f const *)((byte *)local_1 + 0x7c))->k * local_17.k);
		}
		return local_0;
	}
	return true;
}
