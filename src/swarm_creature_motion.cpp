#include "base_definitions.h"
#include "globals.h"
#include "ai_object_iterators.h"
#include "path_point_positions.h"
#include <string.h>
// @flags /O2 /arch:SSE /Gr

point3f *object_get_world_position(long arg_0, point3f *arg_1);
bool projectile_solve_ballistic_arc(real arg_0, real arg_1, point3f const *arg_2, point3f const *arg_3,
	real *arg_4, real const *arg_5, real const *arg_6, bool arg_7, vector3f *arg_8,
	real *arg_9, real *arg_10, real *arg_11, real *arg_12, real *arg_13);
real vector3f_normalize_get_length(vector3f *arg_0);

// Computes a launch velocity to reach a point and retries just above the minimum speed if the limit allows.
// @retail 0x2900b0
bool swarm_creature_solve_launch_velocity(long arg_0, point3f const *arg_1, real arg_2, real arg_3, vector3f *arg_4)
{
	point3f local_0;
	vector3f local_1;
	real local_2;
	object_get_world_position(arg_0, &local_0);
	bool local_3 = projectile_solve_ballistic_arc(arg_2, 1.0f, &local_0, arg_1, &arg_2, NULL, NULL, false,
		&local_1, &local_2, NULL, NULL, NULL, NULL);
	if (!local_3 && arg_2 > 0.0f && arg_3 > arg_2)
	{
		arg_2 += 0.01f;
		local_3 = projectile_solve_ballistic_arc(arg_2, 1.0f, &local_0, arg_1, &arg_2, NULL, NULL, false,
			&local_1, &local_2, NULL, NULL, NULL, NULL);
	}
	if (local_3)
	{
		arg_4->i = local_1.i * local_2;
		arg_4->j = local_1.j * local_2;
		arg_4->k = local_1.k * local_2;
	}
	return local_3;
}

// Uses the active script direction or destination for forward movement and stops if neither is available.
// @retail 0x28f290
bool swarm_creature_get_script_movement(long arg_0, vector3f *arg_1, vector3f *arg_2)
{
	volatile bool local_0 = false;
	s_handler_object_view *local_1 = handler_object_get(arg_0);
	byte *local_2;
	if (!local_1->creature_controller_type)
		local_2 = (byte *)local_1 + local_1->ai_offset;
	else
		local_2 = NULL;
	if (*(short *)(local_2 + 0x2c) == 0)
	{
		if (local_2[0x2b] & 1)
		{
			*arg_1 = *(vector3f *)(local_2 + 0x34);
			*arg_2 = *g_real_math_forward3d;
			return true;
		}
		if (local_2[0x2b] & 0x40)
		{
			point3f local_3;
			vector3f local_4;
			object_get_world_position(arg_0, &local_3);
			path_point_vector_from_world(&local_3, (s_path_node_position const *)(local_2 + 0x30), &local_4);
			if (vector3f_normalize_get_length(&local_4) > 0.0f)
			{
				*arg_1 = local_4;
				*arg_2 = *g_real_math_forward3d;
				return true;
			}
		}
	}
	*arg_2 = *g_real_math_zero_vector3d;
	return local_0;
}

struct s_swarm_creature_motion
{
	byte field_0[0xc];
	long next_creature_index;
	long field_10;
	point3f position;
	long field_20;
	byte field_24[0x5c];
	vector3f forward;
	vector3f up;
};

struct s_swarm_creature_physics
{
	byte field_0[0x12c];
	word field_12c : 5;
	word is_airborne : 1;
	word field_12c_6 : 10;
	byte field_12e[0x4e];
	byte physics_mode;
	byte field_17d[0x73];
	vector3f ground_normal;
};

void object_get_facing_in_world(long arg_0, vector3f *arg_1, vector3f *arg_2);
vector3f *vector3f_get_up_for_forward(vector3f const *arg_0, vector3f *arg_1);

__forceinline void swarm_orientation_cross_product(vector3f const *a, vector3f const *b, vector3f *out)
{
	real k = a->i * b->j - a->j * b->i;
	real j = a->k * b->i - a->i * b->k;
	real i = a->j * b->k - a->k * b->j;
	out->i = i;
	out->j = j;
	out->k = k;
}

// Makes the forward vector perpendicular to the surface normal or derives an up vector from the facing.
// @retail 0x28e600
void swarm_creature_align_facing(long arg_0, s_swarm_creature_motion *arg_1)
{
	s_swarm_creature_physics *local_0 = (s_swarm_creature_physics *)object_get(arg_0);
	if (local_0->physics_mode == 1 && !(bool)local_0->is_airborne)
	{
		vector3f const *new_up = &local_0->ground_normal;
		arg_1->up = *new_up;
		vector3f local_1;
		swarm_orientation_cross_product(&arg_1->up, &arg_1->forward, &local_1);
		if (vector3f_normalize_get_length(&local_1) > 0.0f)
		{
			vector3f *forward = &arg_1->forward;
			swarm_orientation_cross_product(&local_1, &arg_1->up, forward);
			if (vector3f_normalize_get_length(forward) != 0.0f)
				return;
		}
		object_get_facing_in_world(arg_0, &arg_1->forward, &arg_1->up);
	}
	else
		vector3f_get_up_for_forward(&arg_1->forward, &arg_1->up);
}

struct s_swarm_center_view
{
	long field_0;
	long actor_index;
	point3f position;
	short creature_count;
	short field_16;
	long first_creature_index;
};

struct s_swarm_wander_settings
{
	byte field_0[0x14];
	real strength;
	real minimum_blend_time;
	real maximum_blend_time;
	real low_alert_threshold;
	real high_alert_threshold;
};

struct s_ai_wander_state;
void *actor_get_character_swarm_settings(long actor_index);
void ai_update_wander_direction(s_ai_wander_state *state, bool planar, real magnitude,
	real minimum_time, real maximum_time, vector3f *result);

__forceinline real real_clamp_signed_unit(real const &arg_0)
{
	return arg_0 < -1.0f ? -1.0f : arg_0 > 1.0f ? 1.0f : arg_0;
}

__forceinline void swarm_scale_wander_vector(vector3f *arg_0, real arg_1)
{
	arg_0->i = arg_1 * arg_0->i;
	arg_0->j = arg_1 * arg_0->j;
	arg_0->k = arg_0->k * arg_1;
}

__forceinline void swarm_add_wander_movement(vector3f const *arg_0, vector3f const *arg_1, vector3f *arg_2)
{
	arg_2->i = arg_0->i + arg_1->i;
	arg_2->j = arg_0->j + arg_1->j;
	arg_2->k = arg_0->k + arg_1->k;
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

PRIVATE __forceinline void swarm_clamp_movement_input(vector3f *arg_0)
{
    arg_0->i = PIN(arg_0->i, -1.0f, 1.0f);
    arg_0->j = PIN(arg_0->j, -1.0f, 1.0f);
    arg_0->k = PIN(arg_0->k, -1.0f, 1.0f);
}

// Uses a changing horizontal direction to steer an idle creature or add variation to its movement.
// @retail 0x28f3b0
void swarm_creature_apply_wander(long arg_0, long arg_1)
{
	s_handler_object_view *local_0 = handler_object_get(arg_1);
	if (!local_0->creature_controller_type)
	{
		s_swarm_creature_motion *local_1 = (s_swarm_creature_motion *)((byte *)local_0 + local_0->ai_offset);
		if (local_1)
		{
			s_swarm_wander_settings *local_2 = (s_swarm_wander_settings *)actor_get_character_swarm_settings(arg_0);
			if (local_2)
			{
				vector3f local_3 = *g_real_math_zero_vector3d;
				ai_update_wander_direction((s_ai_wander_state *)((byte *)local_1 + 0x64), true, 1.0f,
					local_2->minimum_blend_time, local_2->maximum_blend_time, &local_3);
				real local_4 = *(short *)((byte *)actor_get(arg_0) + 0x86) <= 1 ? local_2->low_alert_threshold : local_2->high_alert_threshold;
				if (local_4 > fabs(local_3.i))
					local_3.i = 0.0f;
				if (local_4 > fabs(local_3.j))
					local_3.j = 0.0f;
				vector3f *local_5 = (vector3f *)((byte *)local_1 + 0x98);
				if (*(short *)((byte *)local_1 + 0x24) == 0)
				{
					real magnitude = vector3f_normalize_get_length(&local_3);
					if (magnitude > 0.0f)
					{
						local_1->forward = local_3;
						swarm_creature_align_facing(arg_1, local_1);
						local_5->i = local_2->strength;
						local_5->j = 0.0f;
						local_5->k = 0.0f;
					}
				}
				else
				{
					swarm_scale_wander_vector(&local_3, local_2->strength);
					swarm_add_wander_movement(local_5, &local_3, local_5);
				}
				swarm_clamp_movement_input(local_5);
			}
		}
	}
}

struct s_object_ai_data;
struct s_actor_object_sample;
void swarm_creature_reset_position(long arg_0, s_object_ai_data *arg_1);
void actor_sample_object_motion(long arg_0, s_actor_object_sample *arg_1);

__forceinline void swarm_add_creature_position(point3f const *arg_0, point3f const *arg_1, point3f *arg_2)
{
	arg_2->x = arg_0->x + arg_1->x;
	arg_2->y = arg_1->y + arg_0->y;
	arg_2->z = arg_1->z + arg_0->z;
}

__forceinline void swarm_scale_position_sum(point3f *arg_0, real const &arg_1)
{
	arg_0->x *= arg_1;
	arg_0->y *= arg_1;
	arg_0->z *= arg_1;
}

PRIVATE __forceinline void swarm_copy_center_point(point3f const *source, point3f *destination)
{
	*destination = *source;
}

/* the perception's centre: starting from the origin, the average of every
   creature's position; the first creature is read before the centre and the
   count are reset */
PRIVATE __forceinline void swarm_recompute_center(s_swarm_center_view *arg_0)
{
	long local_2 = arg_0->first_creature_index;
	swarm_copy_center_point(g_real_math_origin3d, &arg_0->position);
	arg_0->creature_count = 0;
	while (local_2 != NONE)
	{
		s_handler_object_view *local_3 = handler_object_get(local_2);
		s_swarm_creature_motion *local_4;
		if (!local_3->creature_controller_type)
			local_4 = (s_swarm_creature_motion *)((byte *)local_3 + local_3->ai_offset);
		else
			local_4 = NULL;
		swarm_creature_reset_position(local_2, (s_object_ai_data *)local_4);
		swarm_add_creature_position(&arg_0->position, &local_4->position, &arg_0->position);
		arg_0->creature_count++;
		local_2 = local_4->next_creature_index;
	}
	if (arg_0->creature_count > 0)
	{
		real local_5 = 1.0f / arg_0->creature_count;
		swarm_scale_position_sum(&arg_0->position, local_5);
	}
}

// Recounts creatures, averages their positions and refreshes the actor motion from the first creature.
// @retail 0x28f8d0
void swarm_refresh_actor_motion(long arg_0)
{
	s_swarm_center_view *local_0 = (s_swarm_center_view *)perception_get(arg_0);
	if (local_0->actor_index != NONE)
	{
		byte *local_1 = (byte *)actor_get(local_0->actor_index);
		swarm_recompute_center(local_0);
		memset(local_1 + 0x22c, 0, 0xbc);
		*(long *)(local_1 + 0x26c) = NONE;
		*(long *)(local_1 + 0x274) = NONE;
		*(long *)(local_1 + 0x28c) = NONE;
		*(bool *)(local_1 + 0x278) = false;
		actor_sample_object_motion(local_0->first_creature_index, (s_actor_object_sample *)(local_1 + 0x22c));
	}
}
