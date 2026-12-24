#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "path_obstacles_and_smoothing.h"
#include "vector_magnitudes.h"
#include "path.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

real vector3f_normalize_get_length(vector3f *arg_0);
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);

struct s_actor_vehicle_yaw_limits
{
	byte field_0[0x30];
	real maximum_yaw;
	real maximum_yaw_change;
	real yaw_scale;
};

__forceinline real actor_vehicle_clamp_input(real arg_0)
{
	if (-1.0f > arg_0)
		return -1.0f;
	return arg_0 > 1.0f ? 1.0f : arg_0;
}

__forceinline void actor_vehicle_rotate_direction(vector3f const *arg_0, vector3f const *arg_1, real arg_2, vector3f *arg_3)
{
	vector3f const *local_4 = arg_1;
	real local_0 = (real)sin(arg_2);
	real local_1 = (real)cos(arg_2);
	real local_2 = (local_4->i * arg_0->i + arg_0->j * arg_1->j + arg_1->k * arg_0->k) * (1.0f - local_1);
	vector3f local_3;
	local_3.j = local_4->i * arg_0->k - arg_1->k * arg_0->i;
	local_3.k = arg_0->i * arg_1->j - local_4->i * arg_0->j;
	arg_3->i = local_4->i * local_2 + local_1 * arg_0->i - (arg_1->k * arg_0->j - arg_1->j * arg_0->k) * local_0;
	arg_3->j = local_1 * arg_0->j + local_2 * arg_1->j - local_3.j * local_0;
	arg_3->k = arg_1->k * local_2 + local_1 * arg_0->k - local_3.k * local_0;
}

// Adds a path correction to the desired yaw and limits both the turn angle and its change per tick.
// @retail 0x29c860
void actor_vehicle_turn_toward(long arg_0, long arg_1, real arg_4, point2f const *arg_2,
	point2f const *arg_3, vector3f *arg_5)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_actor_vehicle_yaw_limits const *local_1 = (s_actor_vehicle_yaw_limits const *)actor_get_character_vehicle_entry(arg_0, *(long *)object_get(arg_1));
	real local_3 = vector2f_signed_angle_between((vector2f const *)arg_2, (vector2f const *)arg_3);
	local_3 += arg_4;
	if (local_1->yaw_scale > 0.0f)
		local_3 *= local_1->yaw_scale;
	real local_4 = local_1->maximum_yaw > 0.0f ? local_1->maximum_yaw * 0.01745329238474369f : 1.5707963705062866f;
	if (-local_4 > local_3)
		local_3 = -local_4;
	else if (local_3 > local_4)
		local_3 = local_4;
	arg_4 = local_3 - *(real *)((byte *)local_0 + 0x654);
	local_4 = 6.2831854820251465f;
	if (local_1->maximum_yaw_change > 0.0f)
		local_4 = local_1->maximum_yaw_change * 0.01745329238474369f;
	if (-local_4 > arg_4)
		arg_4 = -local_4;
	else if (arg_4 > local_4)
		arg_4 = local_4;
	arg_4 += *(real *)((byte *)local_0 + 0x654);
	vector3f local_7;
	vector3f local_8 = { arg_2->x, arg_2->y, 0.0f };
	actor_vehicle_rotate_direction(&local_8, g_real_math_up3d, arg_4, &local_7);
	*(real *)((byte *)local_0 + 0x65c) = arg_4;
	*arg_5 = local_7;
}

// Turns toward the horizontal movement aim when available and otherwise uses the current heading.
// @retail 0x29cb10
void actor_vehicle_face_aim(long arg_0, long arg_1, point2f const *arg_2, vector3f *arg_3)
{
	s_actor_view *local_0 = actor_get(arg_0);
	vector3f local_1;
	if (*(bool *)((byte *)local_0 + 0x5d1))
	{
		local_1 = *(vector3f *)((byte *)local_0 + 0x5f8);
		local_1.k = 0.0f;
		if (vector3f_normalize_get_length(&local_1) != 0.0f)
			goto local_2;
	}
	local_1 = *(vector3f *)((byte *)local_0 + 0x290);
local_2:
	actor_vehicle_turn_toward(arg_0, arg_1, 0.0f, arg_2, (point2f *)&local_1, arg_3);
}

struct s_actor_vehicle_turn_settings;
struct s_vehicle_turn_obstacles;
struct s_actor_vehicle_turn
{
	byte uses_left_circle;
	bool ends_moving_away;
	byte field_2[2];
	real arc_angle;
	real score;
	point2f field_c;
	byte field_14[4];
	short field_18;
	byte steering_state[0xe];
};

point3f *object_get_world_position(long arg_0, point3f *arg_1);
void actor_update_path_location(long arg_0);
bool actor_has_reached_waypoint(long arg_0, long arg_1, point3f const *arg_2, real arg_3,
	bool *arg_4, bool *arg_5, vector3f *arg_6);
bool actor_build_path_settings(long arg_0, s_path_settings *arg_1);
void obstacle_list_group(s_obstacle_list *arg_0, real arg_1);
void __stdcall obstacle_list_collect_nearby(long arg_1, byte arg_2, s_path_settings const *arg_3,
	s_obstacle_list *arg_4, s_obstacle_list *arg_5, point3f const *arg_6, real arg_7, vector3f const *arg_8,
	vector3f const *arg_0, long arg_9, long arg_10);
real actor_get_turn_adjustment(long arg_0, long arg_1, short arg_2, point2f const *arg_3,
	point2f const *arg_4, point2f const *arg_5, s_obstacle_list const *arg_6);
real actor_get_path_speed_scale(long arg_0, long arg_1, point2f const *arg_2, vector2f const *arg_3,
	vector2f const *arg_4, vector2f const *arg_5, vector2f const *arg_6, real arg_7, bool arg_8);
real vector2f_angle_between(vector2f const *arg_0, vector2f const *arg_1);
bool actor_vehicle_is_turn_clear(long arg_0, s_actor_vehicle_turn *arg_1, s_actor_vehicle_turn_settings const *arg_2,
	point3f const *arg_3, vector3f const *arg_4, vector3f const *arg_5,
	real arg_6, s_vehicle_turn_obstacles const *arg_7);

void actor_request_jump(long arg_0);
void actor_set_boost(long arg_0, bool arg_1);

/* the planar vector expressed against a forward direction and the left direction perpendicular to it */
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

__forceinline real actor_vehicle_normalize_heading(vector3f *arg_0)
{
	arg_0->k = 0.0f;
	return normalize3d(arg_0);
}

// Chooses forward travel or strafing from aim and turn clearance and sets vehicle facing and movement.
// @retail 0x29cbb0
void actor_update_strafing_vehicle(long arg_0, long arg_1, vector3f const *arg_2, vector3f *arg_3,
	short *arg_4, vector3f *arg_5, bool *arg_6, bool *arg_7, short arg_8)
{
	byte *local_0 = (byte *)actor_get(arg_0);
	s_slot_object_view *local_1 = object_get(arg_1);
	long tag_index = *(long *)local_1;
	byte const *local_2 = (byte const *)actor_get_character_vehicle_entry(arg_0, tag_index);
	bool local_3 = false;
	bool local_4 = false;
	bool local_5 = true;
	vector3f direction;
	*(bool *)(local_0 + 0x6d1) = false;
	if (arg_8 == 0)
	{
		*(real *)(local_0 + 0x654) = *(real *)(local_0 + 0x65c);
		*(real *)(local_0 + 0x658) = *(real *)(local_0 + 0x660);
	}
	if (local_1->type == 1)
	{
		if (*(byte *)((byte *)local_1 + 0x34c) > 0)
		{
			local_3 = true;
			*(bool *)(local_0 + 0x5d0) = false;
		}
		else if (0.7f > *(real *)((byte *)local_1 + 0x370))
		{
			local_3 = true;
			if (0.8f > *(real *)((byte *)local_1 + 0x84))
			{
				direction = *(vector3f *)((byte *)local_1 + 0x7c);
				direction.k = 0.0f;
				if (vector3f_normalize_get_length(&direction) > 0.0f)
				{
					*(bool *)(local_0 + 0x5d0) = true;
					vector3f_scale(&direction, 3.0f, (vector3f *)(local_0 + 0x5ec));
				}
				else
					*(bool *)(local_0 + 0x5d0) = false;
			}
		}
	}
	point3f local_7;
	object_get_world_position(arg_1, &local_7);
	vector3f local_8 = *(vector3f *)(local_0 + 0x290);
	if (actor_vehicle_normalize_heading(&local_8) == 0.0f)
		local_8 = *g_real_math_forward3d;
	if (*(bool *)(local_0 + 0x44d))
		*(bool *)(local_0 + 0x6d2) = true;
	vector3f local_9 = *arg_2;
	if (actor_vehicle_normalize_heading(&local_9) == 0.0f)
		*(bool *)(local_0 + 0x5d0) = false;
	real local_10 = magnitude3d(arg_2);
	vector3f local_12 = *g_real_math_zero_vector3d;
	vector3f local_13 = {-local_8.j, local_8.i, 0.0f};
	vector3f local_11;
	copy_vector(&local_11, &local_8);
	if (!local_2)
		*(real *)(local_0 + 0x660) = 0.0f;
	else if (*(bool *)(local_0 + 0x5d0) && !*(bool *)(local_0 + 0x5d2))
	{
		vector3f local_14;
		bool arrived = actor_has_reached_waypoint(arg_0, arg_1, &local_7, local_10, &local_5, &local_4, &local_14);
		if (arrived)
		{
			*(real *)(local_0 + 0x660) = 0.0f;
			actor_vehicle_face_aim(arg_0, arg_1, (point2f *)&local_8, &local_11);
			*arg_7 = true;
		}
		else
		{
			if (local_4)
			{
				local_14.k = 0.0f;
				if (vector3f_normalize_get_length(&local_14) == 0.0f)
					local_4 = false;
			}
			real local_15 = *(real *)(local_2 + 0x44);
			bool local_16 = *(bool *)(local_0 + 0x5d1);
			if (local_16 && dot_product2d((vector2f const *)(local_0 + 0x5f8), (vector2f const *)arg_2) / local_10 > 0.5)
				local_16 = false;
			vector3f movement;
			short local_17;
			if (!local_16 && !(local_15 > local_10 && *(bool *)(local_0 + 0x4d5)))
			{
				local_11 = *arg_2;
				local_11.k = 0.0f;
				if (vector3f_normalize_get_length(&local_11) == 0.0f)
					copy_vector(&local_11, (vector3f *)(local_0 + 0x290));
				local_17 = 1;
			}
			else
			{
				direction = *arg_2;
				local_17 = 0;
				if (local_16)
					local_11 = *(vector3f *)(local_0 + 0x5f8);
				else if (*(bool *)(local_0 + 0x4d5))
					local_11 = *(vector3f *)(local_0 + 0x4d8);
				direction.k = 0.0f;
				local_11.k = 0.0f;
				if (vector3f_normalize_get_length(&local_11) == 0.0f)
					copy_vector(&local_11, (vector3f *)(local_0 + 0x290));
				if (vector3f_normalize_get_length(&direction) == 0.0f)
					direction = local_11;
				planar_vector_in_forward_frame(&direction, &local_8, &movement);
				vector3f_normalize_get_length(&movement);
			}
			s_obstacle_list local_21;
			s_obstacle_list *local_22 = &local_21;
			bool ignore_obstacles = *(bool *)(local_0 + 0x478);
			if (ignore_obstacles)
				local_22 = NULL;
			else
			{
				s_path_settings local_23;
				actor_build_path_settings(arg_0, &local_23);
				local_22->group_count = 0;
				local_22->count = 0;
				local_22->flag0_count = 0;
				local_22->flag3_count = 0;
				*(short *)local_22->unknown08 = 0;
				obstacle_list_collect_nearby(arg_0, true, &local_23, &local_21, 0, &local_7, 20.0f, arg_2, 0, arg_1, NONE);
				real group_radius = *(real *)(local_2 + 0x14);
				obstacle_list_group(&local_21, group_radius);
			}
			if (local_17 == 1)
			{
				actor_update_path_location(arg_0);
				if (*(bool *)(local_0 + 0x278) && *(long *)(local_0 + 0x28c) != NONE)
				{
					s_actor_vehicle_turn local_24;
					real local_angle = vector2f_angle_between((vector2f *)&local_8, (vector2f *)&local_9);
					real side = dot_product2d((vector2f const *)&local_13, (vector2f const *)&local_9);
					local_24.uses_left_circle = side > 0.0f;
					local_24.arc_angle = local_angle;
					local_24.ends_moving_away = false;
					local_24.score = 1.0f;
					local_24.steering_state[10] = true;
					real turn_radius = *(real *)(local_2 + 0x20);
					actor_vehicle_is_turn_clear(arg_0, &local_24, (s_actor_vehicle_turn_settings const *)local_2, &local_7, &local_8, &local_13,
						turn_radius, (s_vehicle_turn_obstacles const *)local_22);
					if (0.9f > local_24.score)
					{
						local_17 = 0;
						planar_vector_in_forward_frame(&local_9, &local_8, &movement);
						vector3f_normalize_get_length(&movement);
						actor_set_boost(arg_0, false);
					}
				}
			}
			real local_26 = 0.0f;
			if (local_4 && local_17 == 1)
			{
				long path_index = *(char *)(local_0 + 0x53a);
				long path_offset = path_index * 0x1c;
				local_26 = actor_get_turn_adjustment(arg_0, arg_1, (short)!local_5,
					(point2f const *)(local_0 + 0x548 + path_offset),
					(point2f const *)&local_7, (point2f const *)&local_14, local_22);
			}
			actor_vehicle_turn_toward(arg_0, arg_1, local_26, (point2f *)&local_8, (point2f *)&local_11, &local_11);
			real local_27 = 1.0f;
			if (local_17 == 0)
				local_12 = movement;
			else
			{
				real local_28 = actor_get_path_speed_scale(arg_0, arg_1, (point2f *)&local_7, (vector2f *)&local_9,
					(vector2f *)&local_11, (vector2f *)&local_8, local_4 ? (vector2f *)&local_14 : NULL, local_10, local_17 != 1);
				real local_29 = *(real *)((byte *)local_1 + 0x90) * local_11.k;
				local_29 += *(real *)((byte *)local_1 + 0x8c) * local_11.j;
				local_29 += *(real *)((byte *)local_1 + 0x88) * local_11.i;
				real local_30 = *(real *)(local_2 + 0x68);
				real local_31;
				if (local_30 > 0.0f)
					local_31 = *(real *)(local_2 + 0x6c);
				else
				{
					local_31 = 4.019999980926514f;
					local_30 = 6.0f;
				}
				local_27 = (local_28 - local_29 / local_30) * local_31 + local_28;
				if (local_27 > 0.0f && *(real *)(local_2 + 0x60) > 0.0f)
				{
					real local_33 = local_27 - *(real *)(local_0 + 0x658);
					if (local_33 > *(real *)(local_2 + 0x60))
						local_33 = *(real *)(local_2 + 0x60);
					local_27 = *(real *)(local_0 + 0x658) + local_33;
				}
				real new_speed = 0.0f > local_27 ? 0.0f : local_27;
				*(real *)(local_0 + 0x660) = new_speed;
				if (-*(real *)(local_2 + 0x50) > local_27)
					local_27 = -*(real *)(local_2 + 0x50);
				else if (local_27 > *(real *)(local_2 + 0x50))
					local_27 = *(real *)(local_2 + 0x50);
				local_12.i = 1.0f;
			}
			local_12.i *= local_27;
			local_12.j *= local_27;
			local_12.k *= local_27;
			local_12.i = actor_vehicle_clamp_input(local_12.i);
			local_12.j = actor_vehicle_clamp_input(local_12.j);
			local_12.k = actor_vehicle_clamp_input(local_12.k);
			*arg_6 = false;
			*(short *)(local_0 + 0x664) = local_17;
		}
	}
	else
	{
		*(real *)(local_0 + 0x660) = 0.0f;
		actor_vehicle_face_aim(arg_0, arg_1, (point2f *)&local_8, &local_11);
	}
	*arg_4 = 0;
	copy_vector(arg_3, &local_11);
	*arg_5 = local_12;
	if (*arg_6 || !*(bool *)(local_0 + 0x5d0))
		actor_set_boost(arg_0, false);
	if (local_3)
		actor_request_jump(arg_0);
}
