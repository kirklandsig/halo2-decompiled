// @flags /O2 /Gr /arch:SSE
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include <math.h>
#include "point2f_normalize.h"

struct s_actor_forward_flight_settings
{
	byte field_0[0x1c];
	real turn_distance;
	byte field_20[0x2c];
	real min_turn_scale;
	real max_throttle;
	byte field_54[0x10];
	real throttle_smoothing;
	real full_throttle_speed;
	real throttle_correction_gain;
};
long actor_choose_animation_mode(long arg_0);
bool actor_has_reached_waypoint(long arg_0, long arg_1, point3f const *arg_2, real arg_3,
	bool *arg_4, bool *arg_5, vector3f *arg_6);
real actor_get_path_speed_scale(long arg_0, long arg_1, point2f const *arg_2,
	vector2f const *arg_3, vector2f const *arg_4, vector2f const *arg_5,
	vector2f const *arg_6, real arg_7, bool arg_8);
point3f *object_get_world_position(long arg_0, point3f *arg_1);
real vector3f_normalize_get_length(vector3f *arg_0);
bool __stdcall actor_flight_avoid_obstacles(long arg_0, long arg_1, vector3f *arg_2,
	vector3f *arg_3, real *arg_4, real *arg_5, bool arg_6);
void actor_flight_turn_toward(long arg_0, long arg_1, vector3f const *arg_2,
	vector3f const *arg_3, real arg_4, vector3f *arg_5);

PRIVATE __forceinline real vector3f_length_or_zero(vector3f arg_0)
{
	real local_0 = (real)sqrt(arg_0.i * arg_0.i + arg_0.j * arg_0.j + arg_0.k * arg_0.k);
	if (fabs(local_0) < 0.0001f) local_0 = 0.0f;
	return local_0;
}
PRIVATE inline real dot_product2d_components(vector2f const *a, real bi, real bj)
{
	real dot = a->i * bi;
	dot += a->j * bj;
	return dot;
}
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))

// Computes planar steering and throttle control for a vehicle actor.
// @retail 0x29ab90
void __stdcall actor_update_forward_flight(long arg_0, long arg_1, vector3f *arg_2,
	vector3f *arg_3, short *arg_4, vector3f *arg_5, bool *arg_6, bool *arg_7, short arg_8)
{
	byte *local_0 = (byte *)actor_get(arg_0);
	s_slot_object_view *local_1 = object_get(arg_1);
	s_actor_forward_flight_settings const *local_2 = (s_actor_forward_flight_settings const *)actor_get_character_vehicle_entry(arg_0, local_1->tag_index);
	*(bool *)(local_0 + 0x6d1) = false;
	if (!arg_8)
	{
		*(real *)(local_0 + 0x658) = *(real *)(local_0 + 0x65c);
		*(real *)(local_0 + 0x660) = *(real *)(local_0 + 0x664);
		*(vector3f *)(local_0 + 0x678) = *(vector3f *)(local_0 + 0x66c);
	}
	if (*(long *)(local_0 + 0x26c) == NONE)
		*(long *)(local_0 + 0x7fc) = actor_choose_animation_mode(arg_0);
	vector3f const *local_3 = (vector3f const *)(local_0 + 0x290);
	vector3f local_4 = *local_3;
	vector3f local_5 = *g_real_math_zero_vector3d;
	vector3f local_6 = *g_real_math_zero_vector3d;
	point3f local_7;
	object_get_world_position(arg_1, &local_7);
	real local_9 = vector3f_length_or_zero(*arg_2);
	if (local_2)
	{
		if (!*(bool *)(local_0 + 0x5d0) || *arg_7)
			vector3f_scale(local_3, 2.0f, arg_2);
		bool local_10;
		bool local_11;
		vector3f local_12;
		if (actor_has_reached_waypoint(arg_0, arg_1, &local_7, local_9, &local_10, &local_11, &local_12))
		{
			*arg_7 = true;
			vector3f_scale(local_3, 2.0f, arg_2);
		}
		actor_update_path_location(arg_0);
		vector2f local_13 = *(vector2f const *)arg_2;
		real local_14 = planar_normalize((point2f *)&local_13);
		vector2f local_15 = *(vector2f const *)local_3;
		planar_normalize((point2f *)&local_15);
		local_4 = *arg_2;
		real local_16 = 1.0f;
		real local_17;
		actor_flight_avoid_obstacles(arg_0, arg_1, &local_4, &local_6, &local_16, &local_17, true);
		if (vector3f_normalize_get_length(&local_4) == 0.0f) local_4 = *local_3;
		real local_19 = 0.05f;
		real local_18;
		if (*(real *)(local_0 + 0x47c) != 0.0f)
			local_18 = *(real *)(local_0 + 0x47c);
		else
		{
			real local_24 = 0.001f;
			real local_25 = local_14 * local_14;
			if (local_25 > local_24) local_24 = local_25;
			real local_20 = local_2->turn_distance * 0.5f;
			local_20 *= local_20;
			local_20 /= local_24;
			local_20 *= 0.5f;
			real local_21 = dot_product2d_components(&local_13, local_15.i, local_15.j);
			real local_26 = local_21 > 0.0f ? local_21 : 0.0f;
			local_18 = (1.0f - local_26) * 0.5f;
			local_18 = local_18 * local_20 * 4.0f;
		}
		if (local_2->min_turn_scale > local_19) local_19 = local_2->min_turn_scale;
		local_18 = PIN(local_18, local_19, 1.0f);
		if (!(local_18 > local_17)) local_18 = local_17;
		vector3f local_27 = local_4;
		actor_flight_turn_toward(arg_0, arg_1, local_3, &local_4, local_18, &local_4);
		*(real *)(local_0 + 0x668) = local_18;
		real local_30 = local_2->max_throttle;
		vector2f local_20 = *(vector2f const *)&local_27;
		planar_normalize((point2f *)&local_20);
		local_30 *= actor_get_path_speed_scale(arg_0, arg_1, (point2f const *)&local_7,
			&local_13, &local_20, &local_15, NULL, local_9, false);
		*arg_6 = false;
		if (local_30 > local_16) local_30 = local_16;
		vector3f_scale(&g_matrix4x3_identity_transform.forward, local_30, &local_5);
		if (local_2->full_throttle_speed > 0.0f)
		{
			vector3f const *local_23 = &local_1->velocity;
			real local_24 = local_23->k * local_3->k + local_23->j * local_3->j + local_23->i * local_3->i;
			real local_25 = local_5.i - local_24 / local_2->full_throttle_speed;
			long local_26 = local_25 < 0.0f ? -1 : 1;
			local_5.i = (real)(sqrt(fabs((double)local_25)) * local_2->throttle_correction_gain * local_26 + local_5.i);
		}
		vector3f_add(&local_5, &local_6, &local_5);
		vector3f previous;
		vector3f_scale(&local_5, 1.0f - local_2->throttle_smoothing, &local_5);
		vector3f_scale((vector3f const *)(local_0 + 0x678), local_2->throttle_smoothing, &previous);
		vector3f_add(&previous, &local_5, &local_5);
		local_5.i = PIN(local_5.i, -1.0f, 1.0f);
		local_5.j = PIN(local_5.j, -1.0f, 1.0f);
		local_5.k = PIN(local_5.k, -1.0f, 1.0f);
		*(short *)(local_0 + 0x656) = NONE;
	}
	*(vector3f *)(local_0 + 0x66c) = local_5;
	*arg_4 = 0;
	*arg_3 = local_4;
	*arg_5 = local_5;
}
