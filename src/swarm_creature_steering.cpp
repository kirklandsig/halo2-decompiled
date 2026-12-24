// @flags /O2 /Gr /arch:SSE
#include "ai_object_iterators.h"
#include "globals.h"
#include "object_markers.h"
#include "normalize3d.h"
#include "vector_products.h"

struct s_swarm_actor_orders
{
	byte field_0[0x1c];
	long group_index;
	byte field_20[0x4a4 - 0x20];
	char steering_order;
	char target_type;
	byte field_4a6[2];
	long target_index;
	byte field_4ac[0x888 - 0x4ac];
};

struct s_swarm_gather_state
{
	byte field_0[8];
	point3f position;
	byte field_14[0x10];
	point3f gather_position;
	bool has_gather_position;
	byte field_31[3];
};

struct s_swarm_creature_motion
{
	word attachment_flags;
	byte field_2[0x12];
	point3f position;
	long field_20;
	short steering_order;
	short movement_mode_ticks;
	byte field_28[0x24];
	short jump_cooldown_ticks;
	byte field_4e[2];
	long prop_ref_index;
	short body_marker_side;
	bool is_gathering;
	bool has_pending_velocity;
	point3f pending_velocity;
	byte field_64[4];
	real current_wander_x;
	byte field_6c[8];
	real previous_wander_x;
	byte field_78[8];
	vector3f forward;
	vector3f up;
	vector3f movement_input;
};

struct s_swarm_steering_object
{
	byte field_0[0x14];
	long parent_index;
	byte field_18[0x58];
	vector3f forward;
	vector3f up;
	byte field_88[0xa4];
	word : 5;
	word is_airborne : 1;
	word : 10;
	byte field_12e[0x134 - 0x12e];
	dword controller_type;
	byte field_138[0x13a - 0x138];
	short ai_offset;
	byte field_13c[0x17c - 0x13c];
	byte physics_mode;
	byte field_17d[0x73];
	vector3f ground_normal;
};

struct s_swarm_steering_distances
{
	real field_0;
	real scatter_distance;
	real field_8;
	real minimum_hold_distance;
	real maximum_hold_distance;
};

struct s_object_ai_data;
struct s_swarm_attachment_marker;
void *actor_get_character_swarm_settings(long arg_0);
void swarm_creature_update_countdown(long arg_0, s_object_ai_data *arg_1);
bool swarm_target_get_location(long arg_0, short arg_1, long *arg_2, point3f *arg_3, vector3f *arg_4);
real vector3f_normalize_get_length(vector3f *arg_0);
bool swarm_creature_solve_launch_velocity(long arg_0, point3f const *arg_1, real arg_2, real arg_3, vector3f *arg_4);
long game_time_seconds_to_ticks(real arg_0);
byte creature_is_playing_request(long arg_0);
void object_detach_from_parent(long arg_0);
point3f *object_get_world_position(long arg_0, point3f *arg_1);
bool swarm_creature_attach_to_body(long arg_2, s_swarm_attachment_marker const *arg_1, vector3f const *arg_0, long arg_3);
bool swarm_creature_get_script_movement(long arg_0, vector3f *arg_1, vector3f *arg_2);
void swarm_creature_align_facing(long arg_0, s_swarm_creature_motion *arg_1);
vector3f *g_real_math_backward3d = (vector3f *)&g_matrix4x3_negative_identity.forward;

__forceinline void swarm_get_displacement(point3f const *arg_0, point3f const *arg_1, vector3f *arg_2)
{
	arg_2->i = arg_0->x - arg_1->x;
	arg_2->j = arg_0->y - arg_1->y;
	arg_2->k = arg_0->z - arg_1->z;
}

// Sets facing, movement and pending jumps from the swarm order, parent object or individual target.
// @retail 0x28e770
void __stdcall swarm_creature_update_steering(long arg_0, long arg_1)
{
	s_swarm_actor_orders *local_0 = &((s_swarm_actor_orders *)g_actors->data)[arg_0 & 0xffff];
	s_swarm_steering_object *local_1 = (s_swarm_steering_object *)handler_object_get(arg_1);
	s_swarm_steering_distances *local_2 = (s_swarm_steering_distances *)actor_get_character_swarm_settings(arg_0);
	if (!local_1->controller_type)
	{
		s_swarm_creature_motion *local_3 = (s_swarm_creature_motion *)((byte *)local_1 + local_1->ai_offset);
		if (local_3 && local_2)
		{
			s_swarm_gather_state *local_4 = (s_swarm_gather_state *)perception_get(local_0->group_index);
			swarm_creature_update_countdown(arg_1, (s_object_ai_data *)local_3);
			short local_5 = local_0->steering_order;
			short local_6 = local_0->target_type;
			long local_7 = local_0->target_index;
			if (local_3->attachment_flags & 1)
			{
				local_5 = 4;
				local_6 = 1;
				local_7 = local_1->parent_index;
			}
			else if (local_3->prop_ref_index != NONE)
			{
				local_5 = 5;
				local_6 = 2;
				local_7 = local_3->prop_ref_index;
			}
			point3f local_8;
			vector3f direction;
			long local_10;
			vector3f target_velocity;
			bool local_11 = swarm_target_get_location(local_7, local_6, &local_10, &local_8, &target_velocity);
			vector3f *local_14 = &local_1->forward;
			local_3->forward = *local_14;
			local_3->up = local_1->up;
			local_3->movement_input = *g_real_math_zero_vector3d;
			if (local_5 != local_3->steering_order)
				local_3->movement_mode_ticks = 0;
			else
				local_3->movement_mode_ticks++;
			vector3f local_13;
			s_object_marker local_15;
			switch (local_5)
			{
			case 0:
			{
				if (!local_4->has_gather_position)
				{
					local_4->gather_position = local_4->position;
					local_4->has_gather_position = true;
				}
				real local_16 = local_4->gather_position.x - local_3->position.x;
				real local_17 = local_4->gather_position.y - local_3->position.y;
				real local_18 = local_4->gather_position.z - local_3->position.z;
				real local_19 = local_18 * local_18 + local_17 * local_17 + local_16 * local_16;
				if (local_3->is_gathering || local_19 > 9.0f)
				{
					if (local_19 < 1.0f)
						local_3->is_gathering = false;
					else
					{
						vector3f goal_direction;
						swarm_get_displacement(&local_4->gather_position, &local_3->position, &goal_direction);
						if (vector3f_normalize_get_length(&goal_direction) > 0.0f)
						{
							local_3->forward = goal_direction;
							local_3->movement_input = *g_real_math_forward3d;
						}
						local_3->is_gathering = true;
					}
				}
				break;
			}
			case 1:
			case 2:
				if (local_11)
				{
					swarm_get_displacement(&local_8, &local_3->position, &local_13);
					real target_distance = vector3f_normalize_get_length(&local_13);
					if (target_distance > 0.0f && !local_3->has_pending_velocity && !(bool)local_1->is_airborne)
					{
						if (local_3->jump_cooldown_ticks > 0)
							goto local_21;
						local_3->forward = local_13;
						local_3->movement_input = *g_real_math_forward3d;
						if (dot3f(&local_3->forward, local_14) > 0.95f)
						{
							if (swarm_creature_solve_launch_velocity(arg_1, (point3f const *)&target_velocity, 0.9f, 2.7f, (vector3f *)&local_3->pending_velocity))
							{
								real local_20 = random_real_between((dword *)g_random_seeds, NULL, 0, 1.0f, 3.0f);
								local_3->has_pending_velocity = true;
								local_3->jump_cooldown_ticks = (short)game_time_seconds_to_ticks(local_20);
							}
						}
					}
				}
				break;
			case 3:
			local_21:
				if (local_11)
				{
					swarm_get_displacement(&local_8, &local_3->position, &local_13);
					real local_22 = vector3f_normalize_get_length(&local_13);
					if (local_22 > 0.0f)
					{
						local_3->forward = local_13;
						if (local_22 > local_2->maximum_hold_distance)
						{
							local_3->movement_input = *g_real_math_forward3d;
							if (local_3->current_wander_x < 0.0f) local_3->current_wander_x = 0.0f;
							if (local_3->previous_wander_x < 0.0f) local_3->previous_wander_x = 0.0f;
						}
						else if (local_22 < local_2->minimum_hold_distance)
						{
							local_3->movement_input = *g_real_math_backward3d;
							if (local_3->current_wander_x > 0.0f) local_3->current_wander_x = 0.0f;
							if (local_3->previous_wander_x > 0.0f) local_3->previous_wander_x = 0.0f;
						}
					}
				}
				break;
			case 4:
				if (!creature_is_playing_request(arg_1) && (real)local_3->movement_mode_ticks * g_game_time_globals->rate > 1.0f)
				{
					object_detach_from_parent(arg_1);
					if (local_11)
					{
						point3f placed_point;
						object_get_world_position(arg_1, &placed_point);
						vector3f offset;
						swarm_get_displacement(&placed_point, &local_8, &offset);
						offset.k = 0.0f;
						if (vector3f_normalize_get_length(&offset) > 0.0f)
						{
							vector3f_add((vector3f const *)&placed_point, &offset, (vector3f *)&local_8);
							if (swarm_creature_solve_launch_velocity(arg_1, &local_8, 0.9f, 2.7f, (vector3f *)&local_3->pending_velocity))
								local_3->has_pending_velocity = true;
						}
					}
				}
				break;
			case 5:
				if (local_11)
				{
					short local_23 = 0;
					switch (local_3->body_marker_side)
					{
					case 0: local_23 = object_find_markers(local_10, 0xf0005b4, &local_15, 1, false); break;
					case 1: local_23 = object_find_markers(local_10, 0xe0005b5, &local_15, 1, false); break;
					}
					if (local_23 > 0)
					{
						point3f placed_point;
						object_get_world_position(arg_1, &placed_point);
						swarm_get_displacement(&local_15.matrix.position, &placed_point, &direction);
						real local_24 = vector3f_normalize_get_length(&direction);
						if (!(local_24 > 0.0f))
							break;
						local_3->forward = direction;
						local_3->movement_input = *g_real_math_forward3d;
						if (local_24 < 0.2f)
						{
							swarm_creature_attach_to_body(arg_1, (s_swarm_attachment_marker const *)&local_15, &direction, local_10);
							break;
						}
						if (local_1->physics_mode != 1 || (bool)local_1->is_airborne)
							break;
						vector3f const *facing = &local_1->ground_normal;
						real local_25 = dot3f(facing, &direction);
						if (!(local_25 < -0.99f || (facing->k > 0.70710677f && local_25 > 0.99f)))
							break;
					}
					local_3->prop_ref_index = NONE;
				}
				break;
			case 6:
				if (local_11)
				{
					swarm_get_displacement(&local_3->position, &local_8, &local_13);
					real local_26 = vector3f_normalize_get_length(&local_13);
					if (local_26 > 0.0f)
					{
						if (local_26 < local_2->scatter_distance)
						{
							local_3->forward = local_13;
							local_3->movement_input = *g_real_math_forward3d;
							swarm_get_displacement(&local_3->position, &local_4->position, &direction);
							if (vector3f_normalize_get_length(&direction) > 0.0f)
							{
								real local_27 = (real)local_3->movement_mode_ticks * g_game_time_globals->rate;
								local_27 = local_27 < 0.0f ? 0.0f : local_27 > 5.0f ? 5.0f : local_27;
								vector3f contribution;
								vector3f_scale(&direction, (1.0f - local_27 * (1.0f / 3.0f)) * 2.0f, &contribution);
								vector3f_add(&local_3->forward, &contribution, &local_3->forward);
								if (vector3f_normalize_get_length(&local_3->forward) == 0.0f)
									local_3->forward = local_13;
							}
						}
						else
						{
							vector3f_scale(&local_13, -1.0f, &local_3->forward);
							local_3->movement_input = *g_real_math_zero_vector3d;
						}
					}
				}
				break;
			case 7:
				swarm_creature_get_script_movement(arg_1, &local_3->forward, &local_3->movement_input);
				break;
			}
			local_3->steering_order = local_5;
			if (local_5 != 0) local_4->has_gather_position = false;
			swarm_creature_align_facing(arg_1, local_3);
		}
	}
}
