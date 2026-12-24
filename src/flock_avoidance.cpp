#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "normalize3d.h"
// @flags /O2 /arch:SSE /Gr

struct s_flock_avoidance_state
{
	byte field_0[0x12];
	short nearby_player_mask;
	point3f disturbance_position;
	real disturbance_strength;
	short disturbance_ticks;
};

struct s_flock_avoidance_settings
{
	byte field_0[0x54];
	real minimum_speed;
	real maximum_speed;
	byte field_5c[0x10];
	real proximity_radius;
	real avoidance_weight;
};

point3f *object_get_world_position(long arg_0, point3f *arg_1);
real vector3f_normalize_get_length(vector3f *arg_0);

__forceinline real vector3f_magnitude(vector3f const *vector)
{
	return (real)sqrt(vector->i * vector->i + (vector->j * vector->j + vector->k * vector->k));
}

__forceinline real vector3f_normalize_with_length(vector3f *arg_0)
{
	real local_0 = vector3f_magnitude(arg_0);
	if (!(fabs(local_0) < 0.0001f))
		vector3f_scale(arg_0, 1.0f / local_0, arg_0);
	else
		local_0 = 0.0f;
	return local_0;
}

__forceinline void vector3f_accumulate_scaled(vector3f *arg_0, real arg_1, vector3f const *arg_2)
{
	arg_0->i = arg_1 * arg_2->i + arg_0->i;
	arg_0->j = arg_2->j * arg_1 + arg_0->j;
	arg_0->k = arg_2->k * arg_1 + arg_0->k;
}

// Computes a steering vector, strength and speed for moving away from players and recent disturbances.
// @retail 0x294050
void flock_compute_avoidance(s_flock_avoidance_state const *arg_0, s_flock_avoidance_settings const *arg_1, point3f const *arg_2,
	vector3f *arg_3, real *arg_4, real *arg_5)
{
	*arg_3 = *g_real_math_zero_vector3d;
	real local_0 = 0.0f;
	real local_1 = 3.0f;
	if (arg_1->proximity_radius > 0.0f)
		local_1 = arg_1->proximity_radius;
	if (arg_0->nearby_player_mask > 0)
	{
		s_record_pool_iterator local_2;
		local_2.data = g_player_records;
		local_2.index = NONE;
		byte *local_3;
		while ((local_3 = data_iterator_next_inlined(&local_2)) != NULL)
		{
			long local_4 = *(long *)(local_3 + 0x2c);
			if (local_4 != NONE)
			{
				point3f local_5;
				object_get_world_position(local_4, &local_5);
				vector3f local_6;
				vector3d_from_points3d(arg_2, &local_5, &local_6);
				real local_7 = vector3f_normalize_with_length(&local_6);
				real local_8;
				if (local_1 > local_7)
					local_8 = 1.0f;
				else if (local_1 * 2.0f > local_7)
					local_8 = (local_1 * 2.0f - local_7) / local_1;
				else
					continue;
				if (local_8 > 0.0f)
				{
					vector3f_accumulate_scaled(arg_3, 0.0f - local_8, &local_6);
					if (local_8 > local_0)
						local_0 = local_8;
				}
			}
		}
	}
	if (arg_0->disturbance_ticks > 0)
	{
		vector3f local_9;
		vector3d_from_points3d(arg_2, &arg_0->disturbance_position, &local_9);
		real local_10 = vector3f_normalize_get_length(&local_9);
		real local_11 = arg_0->disturbance_strength * local_1;
		real local_12 = 0.0f;
		if (local_11 > local_10)
			local_12 = 1.0f;
		else if (local_11 * 2.0f > local_10)
			local_12 = (local_11 * 2.0f - local_10) / local_11;
		if (local_12 > 0.0f)
		{
			local_12 = arg_0->disturbance_strength * local_12;
			vector3f_accumulate_scaled(arg_3, 0.0f - local_12, &local_9);
			if (local_12 > local_0)
				local_0 = local_12;
		}
	}
	if (local_0 > 0.0f)
	{
		vector3f_normalize_get_length(arg_3);
		real local_13 = arg_1->avoidance_weight * local_0;
		arg_3->i *= local_13;
		arg_3->j *= local_13;
		arg_3->k *= local_13;
		*arg_4 = local_0;
		real local_14 = local_0 > 1.0f ? 1.0f : local_0;
		*arg_5 = (arg_1->maximum_speed - arg_1->minimum_speed) * local_14 + arg_1->minimum_speed;
	}
}
