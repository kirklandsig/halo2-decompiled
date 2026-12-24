#include "base_definitions.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"
#include "globals.h"
#include "slot_handler.h"
#include "path_sector_traces.h"
#include "path_obstacles_and_smoothing.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

struct s_actor_vehicle_turn_settings
{
	byte field_0[0x20];
	real turn_radius;
	real minimum_tangent_distance;
};

struct s_actor_vehicle_turn
{
	byte uses_left_circle;
	bool ends_moving_away;
	byte field_2[2];
	real arc_angle;
	real score;
	point2f exit_direction;
	byte field_14[4];
	short candidate_index;
	byte field_1a[0xe];
};

// Rates a turn by angle, travel direction, speed, distance and alignment with the next path segment.
// @retail 0x298c30
void actor_vehicle_score_turn(long arg_0, s_actor_vehicle_turn_settings const *arg_1, real arg_2,
	real arg_3, s_actor_vehicle_turn *arg_4, point2f const *arg_5)
{
	s_slot_object_view *local_0 = object_get(arg_0);
	bool local_1 = arg_4->arc_angle < 0.0f;
	bool local_2 = arg_3 > 0.0;
	real local_3 = 10.0f;
	real local_4;
	if (local_0->type == 1)
	{
		local_4 = *(real *)(g_tag_instances[(*(long *)local_0) & 0xffff].bytes + 0x1f4);
		if (local_4 <= 0.0f)
			local_4 = 15.0f;
	}
	else
		local_4 = 15.0f;
	if ((local_1 || arg_4->ends_moving_away) && local_2)
		local_3 /= (arg_3 / local_4) * 0.5f + 1.0f;
	if (local_1 || arg_4->ends_moving_away)
		local_3 /= arg_1->turn_radius * arg_2 * 0.03333333507180214f + 1.0f;
	if (arg_4->ends_moving_away)
		local_3 *= 0.8f;
	local_3 = (real)(local_3 / (fabs(arg_4->arc_angle) * 0.2f + 1.0f));
	if (arg_5)
		arg_4->score = (arg_4->exit_direction.y * arg_5->y + arg_4->exit_direction.x * arg_5->x + 3.0f) * local_3 * 0.25f;
	else
		arg_4->score = local_3;
}

s_actor_vehicle_turn g_actor_vehicle_turn_candidates[8];
short g_actor_vehicle_turn_candidate_count;

__forceinline real vector2f_normalize_in_place(point2f *arg_0)
{
	real local_0 = (real)sqrt(arg_0->x * arg_0->x + arg_0->y * arg_0->y);
	if (!(0.0001f > fabs(local_0)))
	{
		planar_scale((vector2f *)arg_0, 1.0f / local_0, (vector2f *)arg_0);
	}
	return local_0;
}

real arccosine_clamped(real cosine);
__forceinline void point2f_offset_along_vector(point2f const *arg_0, real arg_1, point2f const *arg_2, point2f *arg_3);
inline void point2f_set(point2f *point, real x, real y);
/* the planar distance of actor_vehicle_generate_turns's loop; retail rounds the root to a real and holds it at
   long double width before the real it returns (the two differences are popped after the root and the stored
   distance stays loaded for the radius compare) */
static __forceinline real point2d_distance(point2f const *a, point2f const *b)
{
	double dx = (double)a->x - b->x;
	double dy = (double)a->y - b->y;
	long double w = (real)sqrt(dy * dy + dx * dx);
	return (real)w;
}

/* a planar rotation by a given sine and cosine */
static __forceinline void rot2d_sc(point2f const *in, real s, real c, point2f *out)
{
	point2f_set(out, c * in->x - s * in->y, in->y * c + in->x * s);
}


__forceinline void actor_vehicle_add_turn(bool arg_1, real const *arg_2, point2f const *arg_3,
	point2f const *arg_4, long arg_5, s_actor_vehicle_turn_settings const *arg_6, real arg_7, real arg_8, point2f const *arg_9, point2f *arg_10)
{
	point2f &local_0 = *arg_10;
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].arc_angle = *arg_2;
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].uses_left_circle = arg_1;
	if (*arg_2 < 0.0f)
	{
		local_0.x = arg_3->x * -1.0f;
		local_0.y = arg_3->y * -1.0f;
	}
	else
		local_0 = *arg_3;
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].ends_moving_away = local_0.y * arg_4->y + local_0.x * arg_4->x < 0.0f;
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction = *arg_3;
	actor_vehicle_score_turn(arg_5, arg_6, arg_7, arg_8, &g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count], arg_9);
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].candidate_index = g_actor_vehicle_turn_candidate_count;
	g_actor_vehicle_turn_candidate_count++;
}

// Builds forward and reverse candidates around the left and right turning circles for a destination.
// @retail 0x298d90
void actor_vehicle_generate_turns(long arg_0, long arg_1, s_actor_vehicle_turn_settings const *arg_2, point2f const *arg_3,
	point2f const *arg_4, point2f const *arg_5, real arg_6, point2f const *arg_7, point2f const *arg_8)
{
	long const *const local_28 = &arg_0;
	long local_29 = *local_28;
	(void)local_29;
	s_slot_object_view *local_0 = object_get(arg_1);
	point2f local_1 = { arg_7->x + arg_8->x, arg_7->y + arg_8->y };
	point2f local_2 = *arg_8;
	vector2f_normalize_in_place(&local_2);
	point2f local_27;
	point2f local_3[2];
	real local_30 = -arg_6;
	point2f_offset_along_vector(arg_7, local_30, arg_4, &local_3[0]);
	point2f_offset_along_vector(arg_7, arg_6, arg_4, &local_3[1]);
	bool local_4 = local_2.x * arg_3->x + local_2.y * arg_3->y >= 0.0;
	point2f const *local_31 = (point2f const *)((byte *)local_0 + 0x88);
	real local_5 = local_31->y * arg_3->y + arg_3->x * local_31->x;
	g_actor_vehicle_turn_candidate_count = 0;
	for (short local_7 = 0; local_7 < 2; local_7++)
	{
		point2f *local_8 = &local_3[local_7];
		bool local_10 = local_7 == 1;
		real local_9 = point2d_distance(&local_1, local_8);
		if (local_9 < arg_2->minimum_tangent_distance)
		{
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].arc_angle = 1.5707963705062866f;
			if (local_7 == 0)
				{
					real _c = cosf(1.5707963705062866f);
					real _s = sinf(-1.5707963705062866f);
					point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction, _c * arg_3->x - _s * arg_3->y, arg_3->x * _s + arg_3->y * _c);
				}
			else
				{
					real _c = cosf(1.5707963705062866f);
					real _s = sinf(1.5707963705062866f);
					point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction, _c * arg_3->x - _s * arg_3->y, arg_3->x * _s + arg_3->y * _c);
				}
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].uses_left_circle = local_10;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].ends_moving_away = false;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].score = 1.0f;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].candidate_index = g_actor_vehicle_turn_candidate_count;
			g_actor_vehicle_turn_candidate_count++;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].arc_angle = -1.5707963705062866f;
			if (local_7 == 0)
				{
					real _c = cosf(-1.5707963705062866f);
					real _s = sinf(1.5707963705062866f);
					point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction, _c * arg_3->x - _s * arg_3->y, arg_3->x * _s + arg_3->y * _c);
				}
			else
				{
					real _c = cosf(-1.5707963705062866f);
					real _s = sinf(-1.5707963705062866f);
					point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction, _c * arg_3->x - _s * arg_3->y, arg_3->x * _s + arg_3->y * _c);
				}
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].uses_left_circle = local_10;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].ends_moving_away = false;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].score = 1.0f;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].candidate_index = g_actor_vehicle_turn_candidate_count;
			g_actor_vehicle_turn_candidate_count++;
		}
		else
		{
			real local_13 = arg_6 / local_9;
			if (local_13 > 1.0)
				local_13 = 1.0f;
			real local_14 = arccosine_clamped(local_13);
			point2f local_15;
			vector2d_from_points2d(local_8, &local_1, &local_15);
			vector2f_normalize_in_place(&local_15);
			real local_16 = dot_product2d((vector2f const *)&local_15, (vector2f const *)arg_4);
			if (local_16 > 1.0)
				local_16 = 1.0f;
			else if (local_16 < -1.0)
				local_16 = -1.0f;
			real local_17 = arccosine_clamped(local_16);
			real local_18;
			if (local_7 != 0)
				local_18 = local_4 ? 3.1415927410125732f - local_17 : local_17 + 3.1415927410125732f;
			else
				local_18 = !local_4 ? 6.2831854820251465f - local_17 : local_17;
			real local_19[2];
			local_19[0] = local_18 + local_14;
			if (local_19[0] > 6.2831854820251465f)
				local_19[0] -= 6.2831854820251465f;
			local_19[1] = local_18 - local_14;
			for (byte local_20 = 0; local_20 < 2; local_20++)
			{
				real local_22 = local_19[local_20] >= 0.0f ? local_19[local_20] - 6.2831854820251465f : local_19[local_20] + 6.2831854820251465f;
				point2f local_32;
				if (local_7 == 0)
					rot2d_sc(arg_3, sinf(-local_22), cosf(local_22), &local_32);
				else
					rot2d_sc(arg_3, sinf(local_22), cosf(local_22), &local_32);
				actor_vehicle_add_turn(local_10, &local_19[local_20], &local_32, &local_2, arg_1, arg_2, local_9, local_5, arg_5, &local_27);
				actor_vehicle_add_turn(local_10, &local_22, &local_32, &local_2, arg_1, arg_2, local_9, local_5, arg_5, &local_27);
			}
		}
	}
}

struct s_vehicle_turn_obstacle
{
	long field_0;
	long object_index;
	point2f center;
	real radius;
};

struct s_vehicle_turn_obstacles
{
	short field_0;
	short entry_count;
	byte field_4[8];
	s_vehicle_turn_obstacle obstacles[64]; // 0x2c0d00 adds no more than 64; verified at 0x2c0d04
};

short path_get_sector_node_index(long arg_0);

__forceinline s_pathfinding_data *pathfinding_get_active_table()
{
	s_pathfinding_data *local_0 = NULL;
	if (*(long *)((byte *)g_loaded_level_section + 0xc4) > 0)
		local_0 = *(s_pathfinding_data **)((byte *)g_loaded_level_section + 0xc8);
	return local_0;
}

__forceinline real point3f_direction_and_distance(point3f const *arg_0, point3f const *arg_1, vector3f *arg_2)
{
	arg_2->i = arg_1->x - arg_0->x;
	arg_2->j = arg_1->y - arg_0->y;
	arg_2->k = arg_1->z - arg_0->z;
	real local_0 = (real)sqrt(arg_2->j * arg_2->j + (arg_2->i * arg_2->i + arg_2->k * arg_2->k));
	if (!(0.0001f > fabs(local_0)))
	{
		real local_1 = 1.0f / local_0;
		vector3f_scale(arg_2, local_1, arg_2);
	}
	else
		local_0 = 0.0f;
	return local_0;
}

__forceinline real point3d_distance(point3f const *arg_0, point3f const *arg_1)
{
	real local_0 = arg_0->x - arg_1->x;
	real local_1 = arg_0->y - arg_1->y;
	real local_2 = arg_0->z - arg_1->z;
	return (real)sqrt(local_0 * local_0 + (local_1 * local_1 + (local_2 * local_2)));
}

__forceinline void actor_vehicle_sample_turn(point2f const *arg_0, real arg_1, real arg_2,
	point3f const *arg_3, real arg_4, point2f *rot, point3f *arg_5)
{
	rot->x = arg_0->x * arg_2 - arg_0->y * arg_1;
	rot->y = arg_0->y * arg_2 + arg_0->x * arg_1;
	arg_5->x = rot->x + arg_3->x;
	arg_5->y = rot->y + arg_3->y;
	arg_5->z = arg_4;
}

__forceinline void point2f_offset_along_vector(point2f const *arg_0, real arg_1,
	point2f const *arg_2, point2f *arg_3)
{
	arg_3->x = arg_1 * arg_2->x + arg_0->x;
	arg_3->y = arg_1 * arg_2->y + arg_0->y;
}

// sweeps a candidate turn arc against pathfinding sectors and obstacles
// @retail 0x299460
bool actor_vehicle_is_turn_clear(long arg_0, s_actor_vehicle_turn *arg_1, s_actor_vehicle_turn_settings const *arg_2,
	point3f const *arg_3, vector3f const *arg_4, vector3f const *arg_5,
	real arg_6, s_vehicle_turn_obstacles const *arg_7)
{
	bool local_0 = true;
	s_actor_view *local_1 = actor_get(arg_0);
	point2f local_2;
	if (arg_1->uses_left_circle)
	{
		point2f_offset_along_vector((point2f const *)arg_3, arg_6, (point2f const *)arg_5, &local_2);
	}
	else
	{
		point2f_offset_along_vector((point2f const *)arg_3, -arg_6, (point2f const *)arg_5, &local_2);
	}
	real local_3 = *(real *)((byte const *)arg_2 + 0x14);
	short local_4 = path_get_sector_node_index(*(long *)((byte *)local_1 + 0x28c));
	point3f *local_5 = (point3f *)((byte *)local_1 + 0x27c);
	vector3f local_6;
	vector3f forward;
	path_node_vector_from_world(local_4, arg_4, &forward);
	path_node_vector_from_world(local_4, arg_5, &local_6);
	point3f local_7;
	if (arg_1->uses_left_circle)
	{
		point2f_offset_along_vector((point2f const *)local_5, arg_6, (point2f const *)&local_6, (point2f *)&local_7);
	}
	else
	{
		real reverse_radius = -arg_6;
		point2f_offset_along_vector((point2f const *)local_5, reverse_radius, (point2f const *)&local_6, (point2f *)&local_7);
	}
	vector3f local_8;
	vector3f_scale(&local_6, -1.0f, &local_8);
	bool local_9 = false;
	bool local_10 = false;
	long local_11 = *(long *)((byte *)local_1 + 0x28c);
	if (local_11 != NONE)
	{
		s_path_trace_result local_12, local_13, local_14;
		path_trace_sectors(pathfinding_get_active_table(), local_5, local_11, NONE, &local_6, local_3, NULL, &local_12);
		long local_15 = ((s_sector_trace_result *)&local_12)->sector_index;
		path_trace_sectors(pathfinding_get_active_table(), local_5, local_11, NONE, &local_8, local_3, NULL, &local_13);
		long local_16 = ((s_sector_trace_result *)&local_13)->sector_index;
		point2f local_17, local_18, local_19;
		if (arg_1->uses_left_circle)
		{
			real scale = -(arg_6 - local_12.distance);
			planar_scale((vector2f const *)&local_6, scale, (vector2f *)&local_17);
			scale = -(local_13.distance + arg_6);
			planar_scale((vector2f const *)&local_6, scale, (vector2f *)&local_18);
			scale = -arg_6;
			planar_scale((vector2f const *)&local_6, scale, (vector2f *)&local_19);
		}
		else
		{
			real forward_scale = local_12.distance + arg_6;
			real reverse_scale = arg_6 - local_13.distance;
			real center_scale = arg_6;
			planar_scale((vector2f const *)&local_6, forward_scale, (vector2f *)&local_17);
			planar_scale((vector2f const *)&local_6, reverse_scale, (vector2f *)&local_18);
			planar_scale((vector2f const *)&local_6, center_scale, (vector2f *)&local_19);
		}
		point3f local_20 = *local_5;
		point3f local_21;
		point2f_offset_along_vector((point2f const *)local_5, local_12.distance, (point2f const *)&local_6, (point2f *)&local_21);
		local_21.z = local_5->z;
		point3f local_22;
		real reverse_offset = -local_13.distance;
		point2f_offset_along_vector((point2f const *)local_5, reverse_offset, (point2f const *)&local_6, (point2f *)&local_22);
		local_22.z = local_5->z;
		short local_23 = (short)ceil(fabs(arg_1->arc_angle) * 1.2732394933700562f);
		real angle_cosine;
		point2f rotated;
		point3f local_24, local_25, local_26;
		for (short local_27 = 1; local_27 <= local_23; local_27++)
		{
			real local_28 = arg_1->arc_angle < 0.0f ? -local_27 * 0.7853981852531433f : local_27 * 0.7853981852531433f;
			if (local_27 == local_23)
				local_28 = arg_1->arc_angle;
			if (!arg_1->uses_left_circle)
				local_28 *= -1.0f;
			real local_29 = sinf(local_28);
			angle_cosine = cosf(local_28);
			if (!local_10)
				actor_vehicle_sample_turn(&local_17, local_29, angle_cosine, &local_7, arg_3->z, &rotated, &local_24);
			actor_vehicle_sample_turn(&local_19, local_29, angle_cosine, &local_7, arg_3->z, &rotated, &local_25);
			if (!local_9)
				actor_vehicle_sample_turn(&local_18, local_29, angle_cosine, &local_7, arg_3->z, &rotated, &local_26);
			real local_31 = point3f_direction_and_distance(&local_20, &local_25, &local_6);
			if (!local_10)
			{
				real local_32 = point3d_distance(&local_21, &local_24);
				local_10 = path_trace_sectors(pathfinding_get_active_table(), &local_21, local_15, NONE, &local_6, local_32, NULL, &local_12);
				if (!local_10)
					local_15 = ((s_sector_trace_result *)&local_12)->sector_index;
				else
					arg_1->score *= 0.8f;
			}
			bool local_33 = path_trace_sectors(pathfinding_get_active_table(), &local_20, local_11, NONE, &local_6, local_31, NULL, &local_14);
			if (!local_33)
				local_11 = ((s_sector_trace_result *)&local_14)->sector_index;
			if (!local_9)
			{
				real local_34 = point3d_distance(&local_22, &local_26);
				local_9 = path_trace_sectors(pathfinding_get_active_table(), &local_22, local_16, NONE, &local_6, local_34, NULL, &local_13);
				if (!local_9)
					local_16 = ((s_sector_trace_result *)&local_13)->sector_index;
				else
					arg_1->score *= 0.8f;
			}
			if (local_33 || (local_10 && local_9))
			{
				arg_1->arc_angle = arg_1->uses_left_circle ? local_28 : -local_28;
				arg_1->score *= (real)(local_27 - 1) / local_23;
				local_0 = false;
				break;
			}
			local_20 = local_25;
			local_21 = local_24;
			local_22 = local_26;
		}
		if (local_0 && arg_7)
		{
			short local_35 = NONE;
			real local_36 = 0.0f;
			for (short local_37 = 0; local_37 < arg_7->entry_count; local_37++)
			{
				s_vehicle_turn_obstacle const *local_38 = &arg_7->obstacles[local_37];
				s_slot_object_view *local_39 = object_get(local_38->object_index);
				if (local_39->type == 0)
				{
					long local_40 = *(long *)((byte *)local_39 + 0x12c);
					if (local_40 != NONE)
					{
						s_actor_view *owner = actor_get(local_40);
						if (game_is_team_hostile(local_1->team, owner->team))
							continue;
					}
				}
				real local_41 = local_2.x - local_38->center.x;
				real local_42 = local_2.y - local_38->center.y;
				real local_43 = (real)sqrt(local_41 * local_41 + local_42 * local_42);
				real local_44 = local_38->radius + local_3 + arg_6;
				real local_45 = arg_6 - local_3 - local_38->radius;
				if (!(local_44 > local_43 && local_43 > local_45))
					continue;
				point2f local_46;
				vector2d_from_points2d(&local_2, &local_38->center, &local_46);
				vector2f_normalize_in_place(&local_46);
				bool local_47 = dot_product2d((vector2f const *)&local_46, (vector2f const *)arg_4) >= 0.0f;
				real local_48 = dot_product2d((vector2f const *)&local_46, (vector2f const *)arg_5);
				real local_49 = arccosine_clamped(local_48 > 1.0 ? 1.0 : local_48 < -1.0 ? -1.0 : local_48);
				real local_50;
				if (arg_1->uses_left_circle)
					local_50 = local_47 ? 3.1415927410125732f - local_49 : local_49 + 3.1415927410125732f;
				else
					local_50 = !local_47 ? 6.2831854820251465f - local_49 : local_49;
				real local_51;
				if (arg_1->arc_angle > 0.0 ? arg_1->arc_angle > local_50 :
					local_50 > arg_1->arc_angle + 6.2831854820251465f)
					local_51 = arg_6 > local_43 ? local_43 - local_45 : local_44 - local_43;
				else
				{
					point2f local_55;
					if (arg_1->uses_left_circle)
					{
						real local_52 = arg_1->arc_angle + 3.1415927410125732f;
						rot2d_sc((point2f const *)arg_5, sinf(local_52), cosf(local_52), &local_55);
					}
					else
					{
						rot2d_sc((point2f const *)arg_5, sinf(-arg_1->arc_angle), cosf(-arg_1->arc_angle), &local_55);
					}
					point2f local_56;
					point2f_offset_along_vector(&local_2, arg_6, &local_55, &local_56);
					vector2d_from_points2d(&local_38->center, &local_56, &local_56);
					local_51 = local_3 + local_38->radius - magnitude2d((vector2f const *)&local_56);
					if (!(local_51 > 0.0f))
						continue;
				}
				local_51 /= local_3;
				if (local_35 == NONE || local_51 > local_36)
				{
					local_35 = local_37;
					local_36 = local_51;
				}
			}
			if (local_35 != NONE)
			{
				local_0 = false;
				if (local_36 > 1.0)
					arg_1->score = 0.0f;
				else
					arg_1->score *= 1.0f - local_36;
			}
		}
		return local_0;
	}
	return true;
}
union vector2f;
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);
extern vector2f *g_real_math_unit_i2d;
real vector3f_normalize_get_length(vector3f *arg_0);
real normalize2d(point2f *arg_0);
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

__forceinline void vector3f_normalize_horizontal(vector3f *arg_0)
{
	arg_0->k = 0.0f;
	real local_0 = (real)sqrt(arg_0->i * arg_0->i + arg_0->j * arg_0->j);
	if (!(0.0001f > fabs(local_0)))
	{
		real local_1 = 1.0f / local_0;
		arg_0->i *= local_1;
		arg_0->j *= local_1;
		arg_0->k *= local_1;
	}
}

// Chooses or continues a turn around obstacles and sets the steering direction and signed throttle.
// @retail 0x29a190
void actor_vehicle_steer_by_arc(long arg_0, long arg_1, vector3f const *arg_2, vector3f *arg_3,
	short *arg_4, real *arg_5, bool *arg_6, bool *arg_7, short arg_8)
{
	byte *local_0 = (byte *)actor_get(arg_0);
	s_slot_object_view *local_1 = object_get(arg_1);
	s_actor_vehicle_turn_settings const *local_2 = (s_actor_vehicle_turn_settings const *)actor_get_character_vehicle_entry(arg_0, *(long *)local_1);
	bool local_3 = false;
	bool local_4 = false;
	if (arg_8 == 0)
	{
		real const *local_rate = (real const *)(local_0 + 0x670);
		*(real *)(local_0 + 0x674) = *local_rate;
	}
	vector3f const *facing_axis = (vector3f const *)(local_0 + 0x290);
	vector3f local_5 = *facing_axis;
	bool *local_turning = (bool *)(local_0 + 0x6d1);
	*local_turning = false;
	vector3f_normalize_horizontal(&local_5);
	point2f const *axis = (point2f const *)g_real_math_unit_i2d;
	real local_6 = vector2f_signed_angle_between((vector2f const *)axis, (vector2f const *)&local_5);
	if (!*(bool *)(local_0 + 0x5d0) || *(bool *)(local_0 + 0x5d2) || !local_2)
	{
		*(real *)(local_0 + 0x670) = 0.0f;
		*(bool *)(local_0 + 0x678) = false;
	}
	else
	{
		point3f local_7;
		object_get_world_position(arg_1, &local_7);
		real local_8 = local_2->turn_radius;
		real local_9 = (real)sqrt(arg_2->i * arg_2->i + arg_2->j * arg_2->j + arg_2->k * arg_2->k);
		actor_update_path_location(arg_0);
		vector3f local_10;
		if (actor_has_reached_waypoint(arg_0, arg_1, &local_7, local_9, &local_4, &local_3, &local_10))
		{
			*arg_7 = true;
		}
		else
		{
			if (local_3)
			{
				local_10.k = 0.0f;
				if (vector3f_normalize_get_length(&local_10) == 0.0f)
					local_3 = false;
			}
			vector3f local_11 = {-local_5.j, local_5.i, 0.0f};
			s_obstacle_list local_12;
			s_obstacle_list *local_13 = &local_12;
			s_path_settings local_14;
			if (*(bool *)(local_0 + 0x478))
				local_13 = NULL;
			else
			{
				actor_build_path_settings(arg_0, &local_14);
				local_12.group_count = 0;
				local_12.count = 0;
				local_12.flag0_count = 0;
				local_12.flag3_count = 0;
				*(short *)local_12.unknown08 = 0;
				obstacle_list_collect_nearby(arg_0, true, &local_14, &local_12, 0, &local_7, local_8 * 3.0f, arg_2, 0, arg_1, NONE);
				obstacle_list_group(&local_12, *(real *)((byte const *)local_2 + 0x14));
			}
			s_actor_vehicle_turn *local_15 = (s_actor_vehicle_turn *)(local_0 + 0x654);
			bool local_16 = true;
			bool local_21 = true;
			if (!*(bool *)(local_0 + 0x40) && *(bool *)(local_0 + 0x678))
			{
				real local_17 = dot_product2d((vector2f const *)&local_15->exit_direction, (vector2f const *)&local_5);
				if (!(local_17 > 0.0f))
					local_16 = false;
				else if (!(local_17 > 0.93f))
				{
					bool local_18 = dot_product2d((vector2f const *)&local_15->exit_direction, (vector2f const *)&local_11) > 0.0f;
					if (local_15->uses_left_circle)
						local_16 = (local_15->arc_angle > 0.0f && !local_18) || (local_15->arc_angle < 0.0f && local_18);
					else
						local_16 = (local_15->arc_angle > 0.0f && local_18) || (local_15->arc_angle < 0.0f && !local_18);
				}
			}
			if (local_16)
			{
				actor_vehicle_generate_turns(arg_0, arg_1, local_2, (point2f *)&local_5, (point2f *)&local_11,
					local_3 ? (point2f *)&local_10 : NULL, local_8, (point2f *)&local_7, (point2f const *)arg_2);
				short local_19 = *(short *)(local_0 + 0x66c);
				if (local_19 >= 0 && local_19 < g_actor_vehicle_turn_candidate_count)
					g_actor_vehicle_turn_candidates[local_19].score *= 1.25f;
				short local_20 = 0;
				local_21 = false;
				for (;;)
				{
					short local_22 = NONE;
					real local_23 = 0.0f;
					for (short local_24 = 0; local_24 < g_actor_vehicle_turn_candidate_count; local_24++)
					{
						if (g_actor_vehicle_turn_candidates[local_24].score > local_23)
						{
							local_23 = g_actor_vehicle_turn_candidates[local_24].score;
							local_22 = local_24;
						}
					}
					if (local_22 == NONE)
						break;
					if (local_20 & (1 << local_22))
					{
						if (!(g_actor_vehicle_turn_candidates[local_22].score > 0.0f))
							break;
						local_21 = true;
					}
					if (actor_vehicle_is_turn_clear(arg_0, &g_actor_vehicle_turn_candidates[local_22], local_2, &local_7,
						&local_5, &local_11, local_8, (s_vehicle_turn_obstacles const *)local_13))
						local_21 = true;
					else
					{
						local_20 |= 1 << local_22;
						if (!local_21)
							continue;
					}
					local_15->uses_left_circle = g_actor_vehicle_turn_candidates[local_22].uses_left_circle;
					local_15->ends_moving_away = g_actor_vehicle_turn_candidates[local_22].ends_moving_away;
					local_15->arc_angle = g_actor_vehicle_turn_candidates[local_22].arc_angle;
					local_15->score = g_actor_vehicle_turn_candidates[local_22].score;
					local_15->exit_direction = g_actor_vehicle_turn_candidates[local_22].exit_direction;
					local_15->candidate_index = g_actor_vehicle_turn_candidates[local_22].candidate_index;
					*(bool *)(local_0 + 0x678) = true;
					break;
				}
			}
			else
			{
				if (local_15->uses_left_circle)
					local_15->arc_angle -= local_6 - *(real *)(local_0 + 0x668);
				else
					local_15->arc_angle += local_6 - *(real *)(local_0 + 0x668);
				local_15->arc_angle = -3.1415927410125732f > local_15->arc_angle ? -3.1415927410125732f :
					(local_15->arc_angle > 3.1415927410125732f ? 3.1415927410125732f : local_15->arc_angle);
			}
			if (local_21)
			{
				real local_27 = 0.0f;
				if (local_3 && local_15->arc_angle > 0.0f && !local_15->ends_moving_away)
				{
					long path_offset = *(char *)(local_0 + 0x53a) * 0x1c;
					local_27 = actor_get_turn_adjustment(arg_0, arg_1, (short)!local_4,
						(point2f const *)(local_0 + 0x548 + path_offset),
						(point2f const *)&local_7, (point2f const *)&local_10, local_13);
				}
				real local_28 = *(real *)((byte const *)local_2 + 0x30) * 0.01745329238474369f;
				real local_29 = *(real *)((byte const *)local_2 + 0x38);
				real local_30;
				if (local_15->uses_left_circle)
				{
					local_30 = (local_27 + local_15->arc_angle) * local_29;
					if (local_15->arc_angle < 0.0f && local_15->ends_moving_away)
						local_30 = -local_28;
				}
				else
				{
					local_30 = (local_27 - local_15->arc_angle) * local_29;
					if (local_15->arc_angle < 0.0f && local_15->ends_moving_away)
						local_30 = local_28;
				}
				if (-local_28 > local_30)
					local_30 = -local_28;
				else if (local_30 > local_28)
					local_30 = local_28;
				real local_31 = (real)sin(local_30);
				real local_32 = (real)cos(local_30);
				arg_3->k = 0.0f;
				arg_3->i = local_5.i * local_32 - local_31 * local_5.j;
				arg_3->j = local_31 * local_5.i + local_32 * local_5.j;
				if (vector3f_normalize_get_length(arg_3) == 0.0f)
					*arg_3 = *facing_axis;
				real local_33;
				if (local_15->arc_angle >= 0.0f)
				{
					point2f local_34 = *(point2f const *)arg_2;
					normalize2d(&local_34);
					local_33 = actor_get_path_speed_scale(arg_0, arg_1, (point2f *)&local_7, (vector2f *)&local_34,
						(vector2f *)arg_3, (vector2f *)&local_5, local_3 ? (vector2f *)&local_10 : NULL, local_9, false);
				}
				else
					local_33 = -1.0f;
				vector3f const *velocity = (vector3f const *)((byte *)local_1 + 0x88);
				real local_35 = velocity->j * local_5.j;
				local_35 += velocity->k * local_5.k;
				local_35 += velocity->i * local_5.i;
				real local_36 = *(real *)((byte const *)local_2 + 0x68);
				real local_37;
				if (local_36 > 0.0f)
					local_37 = *(real *)((byte const *)local_2 + 0x6c);
				else
				{
					local_37 = 4.019999980926514f;
					local_36 = 6.0f;
				}
				real local_38 = (local_33 - local_35 / local_36) * local_37 + local_33;
				if (local_38 > 0.0f && *(real *)((byte const *)local_2 + 0x60) > 0.0f)
				{
					real local_40 = local_38 - *(real *)(local_0 + 0x674);
					if (local_40 > *(real *)((byte const *)local_2 + 0x60))
						local_40 = *(real *)((byte const *)local_2 + 0x60);
					local_38 = *(real *)(local_0 + 0x674) + local_40;
				}
				*(real *)(local_0 + 0x670) = 0.0f > local_38 ? 0.0f : local_38;
				*arg_5 = local_38;
				*arg_5 = *arg_5 > *(real *)((byte const *)local_2 + 0x50) ?
					*(real *)((byte const *)local_2 + 0x50) :
					(-*(real *)((byte const *)local_2 + 0x50) > *arg_5 ?
						-*(real *)((byte const *)local_2 + 0x50) : *arg_5);
				*arg_5 = *arg_5 > 1.0f ? 1.0f : (-1.0f > *arg_5 ? -1.0f : *arg_5);
				*arg_6 = false;
			}
			else
			{
				*(bool *)(local_0 + 0x5d0) = false;
				*(short *)(local_0 + 0x5d6) = 0;
				*local_turning = false;
				*arg_6 = true;
			}
			*arg_4 = 0;
		}
	}
	*(real *)(local_0 + 0x668) = local_6;
}
