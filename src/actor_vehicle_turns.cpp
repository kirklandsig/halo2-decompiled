// @flags /O2 /arch:SSE /Gr
/* The steering of actors that drive a vehicle which turns in circles. It takes the best clear arc, forward
   or in reverse, on the turning circles to the left and right. In the actor, +0x654 holds the turn (valid
   when +0x678 is set), +0x668 the heading on the last tick, +0x670 and +0x674 the throttle of this tick and
   of the last. */

#include "base_definitions.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"
#include "globals.h"
#include "slot_handler.h"
#include "path_sector_traces.h"
#include "path_obstacles_and_smoothing.h"
#include <math.h>

/* the part of the character's settings for its vehicle that shapes the turning circles */
struct s_actor_vehicle_turn_settings
{
	byte field_0[0x20];
	real turn_radius;
	real minimum_tangent_distance;
};

/* An arc on the left or right turning circle. arc_angle is in radians, negative in reverse.
   ends_moving_away says that the vehicle leaves the arc moving away from the waypoint. exit_direction is
   the facing at the end. */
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

// Rates a turn from 10 downward. Long arcs lose, and so do turns in reverse or away from the waypoint, the
// more the faster the vehicle moves forward and the farther the waypoint is. An exit direction that agrees
// with the next path segment keeps the rating, one against it halves it.
// @retail 0x298c30
void actor_vehicle_score_turn(long object_index, s_actor_vehicle_turn_settings const *settings, real center_distance,
	real forward_speed, s_actor_vehicle_turn *turn, point2f const *next_direction)
{
	s_slot_object_view *object = object_get(object_index);
	bool is_reverse = turn->arc_angle < 0.0f;
	bool is_moving_forward = forward_speed > 0.0;
	real rating = 10.0f;
	real maximum_speed;
	if (object->type == 1)
	{
		maximum_speed = *(real *)(g_tag_instances[(*(long *)object) & 0xffff].bytes + 0x1f4);
		if (maximum_speed <= 0.0f)
			maximum_speed = 15.0f;
	}
	else
		maximum_speed = 15.0f;
	if ((is_reverse || turn->ends_moving_away) && is_moving_forward)
		rating /= (forward_speed / maximum_speed) * 0.5f + 1.0f;
	if (is_reverse || turn->ends_moving_away)
		rating /= settings->turn_radius * center_distance * 0.03333333507180214f + 1.0f;
	if (turn->ends_moving_away)
		rating *= 0.8f;
	rating = (real)(rating / (fabs(turn->arc_angle) * 0.2f + 1.0f));
	if (next_direction)
		turn->score = (turn->exit_direction.y * next_direction->y + turn->exit_direction.x * next_direction->x + 3.0f) * rating * 0.25f;
	else
		turn->score = rating;
}

/* the turns that actor_vehicle_generate_turns found last: up to four for each of the two circles */
s_actor_vehicle_turn g_actor_vehicle_turn_candidates[8];
short g_actor_vehicle_turn_candidate_count;

// Makes a planar vector unit length, unless it is shorter than 0.0001, and returns the length it had.
__forceinline real vector2f_normalize_in_place(point2f *vector)
{
	real length = (real)sqrt(vector->x * vector->x + vector->y * vector->y);
	if (!(0.0001f > fabs(length)))
	{
		planar_scale((vector2f *)vector, 1.0f / length, (vector2f *)vector);
	}
	return length;
}

real arccosine_clamped(real cosine);
__forceinline void point2f_offset_along_vector(point2f const *point, real distance, point2f const *direction, point2f *result);
inline void point2f_set(point2f *point, real x, real y);

/* the planar distance between two points. The mix of precisions is there to match the original's code. */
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

// Adds a turn to the candidates and rates it. tangent_direction is the facing at the end of the arc; in
// reverse the vehicle travels the opposite way there.
__forceinline void actor_vehicle_add_turn(bool on_left_circle, real const *angle, point2f const *tangent_direction,
	point2f const *target_direction, long object_index, s_actor_vehicle_turn_settings const *settings, real center_distance, real forward_speed, point2f const *next_direction, point2f *travel_direction_out)
{
	point2f &travel_direction = *travel_direction_out;
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].arc_angle = *angle;
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].uses_left_circle = on_left_circle;
	if (*angle < 0.0f)
	{
		travel_direction.x = tangent_direction->x * -1.0f;
		travel_direction.y = tangent_direction->y * -1.0f;
	}
	else
		travel_direction = *tangent_direction;
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].ends_moving_away = travel_direction.y * target_direction->y + travel_direction.x * target_direction->x < 0.0f;
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction = *tangent_direction;
	actor_vehicle_score_turn(object_index, settings, center_distance, forward_speed, &g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count], next_direction);
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].candidate_index = g_actor_vehicle_turn_candidate_count;
	g_actor_vehicle_turn_candidate_count++;
}

// Lists the turns that lead to the waypoint. On each circle there are two tangents through the waypoint, and
// each is reached both forward and in reverse. A waypoint too near to the circle's center gets a quarter turn
// forward and one in reverse instead, both with a score of 1.
// @retail 0x298d90
void actor_vehicle_generate_turns(long actor_index, long object_index, s_actor_vehicle_turn_settings const *settings, point2f const *facing,
	point2f const *left, point2f const *next_direction, real turn_radius, point2f const *position, point2f const *waypoint_offset)
{
	long const *const actor_index_reference = &actor_index;
	long unused_actor_index = *actor_index_reference;
	(void)unused_actor_index;
	s_slot_object_view *object = object_get(object_index);
	point2f destination = { position->x + waypoint_offset->x, position->y + waypoint_offset->y };
	point2f target_direction = *waypoint_offset;
	vector2f_normalize_in_place(&target_direction);
	point2f travel_direction;
	point2f circle_centers[2];
	real right_offset = -turn_radius;
	point2f_offset_along_vector(position, right_offset, left, &circle_centers[0]);
	point2f_offset_along_vector(position, turn_radius, left, &circle_centers[1]);
	bool target_is_ahead = target_direction.x * facing->x + target_direction.y * facing->y >= 0.0;
	point2f const *velocity = (point2f const *)((byte *)object + 0x88);
	real forward_speed = velocity->y * facing->y + facing->x * velocity->x;
	g_actor_vehicle_turn_candidate_count = 0;
	for (short side = 0; side < 2; side++)
	{
		point2f *circle_center = &circle_centers[side];
		bool on_left_circle = side == 1;
		real center_distance = point2d_distance(&destination, circle_center);
		if (center_distance < settings->minimum_tangent_distance)
		{
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].arc_angle = 1.5707963705062866f;
			if (side == 0)
				{
					real _c = cosf(1.5707963705062866f);
					real _s = sinf(-1.5707963705062866f);
					point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction, _c * facing->x - _s * facing->y, facing->x * _s + facing->y * _c);
				}
			else
				{
					real _c = cosf(1.5707963705062866f);
					real _s = sinf(1.5707963705062866f);
					point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction, _c * facing->x - _s * facing->y, facing->x * _s + facing->y * _c);
				}
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].uses_left_circle = on_left_circle;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].ends_moving_away = false;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].score = 1.0f;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].candidate_index = g_actor_vehicle_turn_candidate_count;
			g_actor_vehicle_turn_candidate_count++;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].arc_angle = -1.5707963705062866f;
			if (side == 0)
				{
					real _c = cosf(-1.5707963705062866f);
					real _s = sinf(1.5707963705062866f);
					point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction, _c * facing->x - _s * facing->y, facing->x * _s + facing->y * _c);
				}
			else
				{
					real _c = cosf(-1.5707963705062866f);
					real _s = sinf(-1.5707963705062866f);
					point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction, _c * facing->x - _s * facing->y, facing->x * _s + facing->y * _c);
				}
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].uses_left_circle = on_left_circle;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].ends_moving_away = false;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].score = 1.0f;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].candidate_index = g_actor_vehicle_turn_candidate_count;
			g_actor_vehicle_turn_candidate_count++;
		}
		else
		{
			real tangent_cosine = turn_radius / center_distance;
			if (tangent_cosine > 1.0)
				tangent_cosine = 1.0f;
			real tangent_angle = arccosine_clamped(tangent_cosine);
			point2f destination_direction;
			vector2d_from_points2d(circle_center, &destination, &destination_direction);
			vector2f_normalize_in_place(&destination_direction);
			real left_cosine = dot_product2d((vector2f const *)&destination_direction, (vector2f const *)left);
			if (left_cosine > 1.0)
				left_cosine = 1.0f;
			else if (left_cosine < -1.0)
				left_cosine = -1.0f;
			real left_angle = arccosine_clamped(left_cosine);
			real destination_angle;
			if (side != 0)
				destination_angle = target_is_ahead ? 3.1415927410125732f - left_angle : left_angle + 3.1415927410125732f;
			else
				destination_angle = !target_is_ahead ? 6.2831854820251465f - left_angle : left_angle;
			real tangent_arcs[2];
			tangent_arcs[0] = destination_angle + tangent_angle;
			if (tangent_arcs[0] > 6.2831854820251465f)
				tangent_arcs[0] -= 6.2831854820251465f;
			tangent_arcs[1] = destination_angle - tangent_angle;
			for (byte tangent_index = 0; tangent_index < 2; tangent_index++)
			{
				real opposite_arc = tangent_arcs[tangent_index] >= 0.0f ? tangent_arcs[tangent_index] - 6.2831854820251465f : tangent_arcs[tangent_index] + 6.2831854820251465f;
				point2f tangent_direction;
				if (side == 0)
					rot2d_sc(facing, sinf(-opposite_arc), cosf(opposite_arc), &tangent_direction);
				else
					rot2d_sc(facing, sinf(opposite_arc), cosf(opposite_arc), &tangent_direction);
				actor_vehicle_add_turn(on_left_circle, &tangent_arcs[tangent_index], &tangent_direction, &target_direction, object_index, settings, center_distance, forward_speed, next_direction, &travel_direction);
				actor_vehicle_add_turn(on_left_circle, &opposite_arc, &tangent_direction, &target_direction, object_index, settings, center_distance, forward_speed, next_direction, &travel_direction);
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

/* the obstacles near the vehicle; the same layout as s_obstacle_list */
struct s_vehicle_turn_obstacles
{
	short field_0;
	short entry_count;
	byte field_4[8];
	s_vehicle_turn_obstacle obstacles[64]; // obstacle_list_add stops at 64
};

short path_get_sector_node_index(long sector_index);

// Returns the pathfinding data of the loaded structure bsp, or null when it has none.
__forceinline s_pathfinding_data *pathfinding_get_active_table()
{
	s_pathfinding_data *pathfinding = NULL;
	if (*(long *)((byte *)g_loaded_level_section + 0xc4) > 0)
		pathfinding = *(s_pathfinding_data **)((byte *)g_loaded_level_section + 0xc8);
	return pathfinding;
}

// Gives the unit direction from one point to another and returns their distance, or 0 when they coincide.
__forceinline real point3f_direction_and_distance(point3f const *from, point3f const *to, vector3f *direction)
{
	direction->i = to->x - from->x;
	direction->j = to->y - from->y;
	direction->k = to->z - from->z;
	real distance = (real)sqrt(direction->j * direction->j + (direction->i * direction->i + direction->k * direction->k));
	if (!(0.0001f > fabs(distance)))
	{
		real inverse_distance = 1.0f / distance;
		vector3f_scale(direction, inverse_distance, direction);
	}
	else
		distance = 0.0f;
	return distance;
}

__forceinline real point3d_distance(point3f const *from, point3f const *to)
{
	real delta_x = from->x - to->x;
	real delta_y = from->y - to->y;
	real delta_z = from->z - to->z;
	return (real)sqrt(delta_x * delta_x + (delta_y * delta_y + (delta_z * delta_z)));
}

// Turns an offset from the circle's center by an angle and gives the point there at the given height.
__forceinline void actor_vehicle_sample_turn(point2f const *offset, real sine, real cosine,
	point3f const *center, real height, point2f *rot, point3f *result)
{
	rot->x = offset->x * cosine - offset->y * sine;
	rot->y = offset->y * cosine + offset->x * sine;
	result->x = rot->x + center->x;
	result->y = rot->y + center->y;
	result->z = height;
}

__forceinline void point2f_offset_along_vector(point2f const *point, real distance,
	point2f const *direction, point2f *result)
{
	result->x = distance * direction->x + point->x;
	result->y = distance * direction->y + point->y;
}

// Follows a turn in steps of 45 degrees and returns whether it is clear; always so without a known sector.
// One blocked side of the vehicle costs a fifth of the score. A blocked middle, or two blocked sides, cut
// the arc short and lower the score to match. The deepest overlap with an obstacle lowers it too, but
// bipeds of hostile teams do not count as obstacles.
// @retail 0x299460
bool actor_vehicle_is_turn_clear(long actor_index, s_actor_vehicle_turn *turn, s_actor_vehicle_turn_settings const *settings,
	point3f const *position, vector3f const *facing, vector3f const *left,
	real turn_radius, s_vehicle_turn_obstacles const *obstacle_list)
{
	bool is_clear = true;
	s_actor_view *actor = actor_get(actor_index);
	point2f circle_center;
	if (turn->uses_left_circle)
	{
		point2f_offset_along_vector((point2f const *)position, turn_radius, (point2f const *)left, &circle_center);
	}
	else
	{
		point2f_offset_along_vector((point2f const *)position, -turn_radius, (point2f const *)left, &circle_center);
	}
	real clearance = *(real *)((byte const *)settings + 0x14);
	short node_index = path_get_sector_node_index(*(long *)((byte *)actor + 0x28c));
	point3f *path_position = (point3f *)((byte *)actor + 0x27c);
	vector3f trace_direction;
	vector3f forward;
	path_node_vector_from_world(node_index, facing, &forward);
	path_node_vector_from_world(node_index, left, &trace_direction);
	point3f path_circle_center;
	if (turn->uses_left_circle)
	{
		point2f_offset_along_vector((point2f const *)path_position, turn_radius, (point2f const *)&trace_direction, (point2f *)&path_circle_center);
	}
	else
	{
		real reverse_radius = -turn_radius;
		point2f_offset_along_vector((point2f const *)path_position, reverse_radius, (point2f const *)&trace_direction, (point2f *)&path_circle_center);
	}
	vector3f right;
	vector3f_scale(&trace_direction, -1.0f, &right);
	bool right_blocked = false;
	bool left_blocked = false;
	long middle_sector = *(long *)((byte *)actor + 0x28c);
	if (middle_sector != NONE)
	{
		s_path_trace_result left_trace, right_trace, middle_trace;
		path_trace_sectors(pathfinding_get_active_table(), path_position, middle_sector, NONE, &trace_direction, clearance, NULL, &left_trace);
		long left_sector = ((s_sector_trace_result *)&left_trace)->sector_index;
		path_trace_sectors(pathfinding_get_active_table(), path_position, middle_sector, NONE, &right, clearance, NULL, &right_trace);
		long right_sector = ((s_sector_trace_result *)&right_trace)->sector_index;
		point2f left_offset, right_offset, middle_offset;
		if (turn->uses_left_circle)
		{
			real scale = -(turn_radius - left_trace.distance);
			planar_scale((vector2f const *)&trace_direction, scale, (vector2f *)&left_offset);
			scale = -(right_trace.distance + turn_radius);
			planar_scale((vector2f const *)&trace_direction, scale, (vector2f *)&right_offset);
			scale = -turn_radius;
			planar_scale((vector2f const *)&trace_direction, scale, (vector2f *)&middle_offset);
		}
		else
		{
			real forward_scale = left_trace.distance + turn_radius;
			real reverse_scale = turn_radius - right_trace.distance;
			real center_scale = turn_radius;
			planar_scale((vector2f const *)&trace_direction, forward_scale, (vector2f *)&left_offset);
			planar_scale((vector2f const *)&trace_direction, reverse_scale, (vector2f *)&right_offset);
			planar_scale((vector2f const *)&trace_direction, center_scale, (vector2f *)&middle_offset);
		}
		point3f middle_point = *path_position;
		point3f left_point;
		point2f_offset_along_vector((point2f const *)path_position, left_trace.distance, (point2f const *)&trace_direction, (point2f *)&left_point);
		left_point.z = path_position->z;
		point3f right_point;
		real reverse_offset = -right_trace.distance;
		point2f_offset_along_vector((point2f const *)path_position, reverse_offset, (point2f const *)&trace_direction, (point2f *)&right_point);
		right_point.z = path_position->z;
		short step_count = (short)ceil(fabs(turn->arc_angle) * 1.2732394933700562f);
		real angle_cosine;
		point2f rotated;
		point3f next_left_point, next_middle_point, next_right_point;
		for (short step = 1; step <= step_count; step++)
		{
			real step_angle = turn->arc_angle < 0.0f ? -step * 0.7853981852531433f : step * 0.7853981852531433f;
			if (step == step_count)
				step_angle = turn->arc_angle;
			if (!turn->uses_left_circle)
				step_angle *= -1.0f;
			real angle_sine = sinf(step_angle);
			angle_cosine = cosf(step_angle);
			if (!left_blocked)
				actor_vehicle_sample_turn(&left_offset, angle_sine, angle_cosine, &path_circle_center, position->z, &rotated, &next_left_point);
			actor_vehicle_sample_turn(&middle_offset, angle_sine, angle_cosine, &path_circle_center, position->z, &rotated, &next_middle_point);
			if (!right_blocked)
				actor_vehicle_sample_turn(&right_offset, angle_sine, angle_cosine, &path_circle_center, position->z, &rotated, &next_right_point);
			real middle_distance = point3f_direction_and_distance(&middle_point, &next_middle_point, &trace_direction);
			if (!left_blocked)
			{
				real left_distance = point3d_distance(&left_point, &next_left_point);
				left_blocked = path_trace_sectors(pathfinding_get_active_table(), &left_point, left_sector, NONE, &trace_direction, left_distance, NULL, &left_trace);
				if (!left_blocked)
					left_sector = ((s_sector_trace_result *)&left_trace)->sector_index;
				else
					turn->score *= 0.8f;
			}
			bool middle_blocked = path_trace_sectors(pathfinding_get_active_table(), &middle_point, middle_sector, NONE, &trace_direction, middle_distance, NULL, &middle_trace);
			if (!middle_blocked)
				middle_sector = ((s_sector_trace_result *)&middle_trace)->sector_index;
			if (!right_blocked)
			{
				real right_distance = point3d_distance(&right_point, &next_right_point);
				right_blocked = path_trace_sectors(pathfinding_get_active_table(), &right_point, right_sector, NONE, &trace_direction, right_distance, NULL, &right_trace);
				if (!right_blocked)
					right_sector = ((s_sector_trace_result *)&right_trace)->sector_index;
				else
					turn->score *= 0.8f;
			}
			if (middle_blocked || (left_blocked && right_blocked))
			{
				turn->arc_angle = turn->uses_left_circle ? step_angle : -step_angle;
				turn->score *= (real)(step - 1) / step_count;
				is_clear = false;
				break;
			}
			middle_point = next_middle_point;
			left_point = next_left_point;
			right_point = next_right_point;
		}
		if (is_clear && obstacle_list)
		{
			short worst_index = NONE;
			real worst_overlap = 0.0f;
			for (short obstacle_index = 0; obstacle_index < obstacle_list->entry_count; obstacle_index++)
			{
				s_vehicle_turn_obstacle const *obstacle = &obstacle_list->obstacles[obstacle_index];
				s_slot_object_view *object = object_get(obstacle->object_index);
				if (object->type == 0)
				{
					long owner_index = *(long *)((byte *)object + 0x12c);
					if (owner_index != NONE)
					{
						s_actor_view *owner = actor_get(owner_index);
						if (game_is_team_hostile(actor->team, owner->team))
							continue;
					}
				}
				real delta_x = circle_center.x - obstacle->center.x;
				real delta_y = circle_center.y - obstacle->center.y;
				real center_distance = (real)sqrt(delta_x * delta_x + delta_y * delta_y);
				real outer_limit = obstacle->radius + clearance + turn_radius;
				real inner_limit = turn_radius - clearance - obstacle->radius;
				if (!(outer_limit > center_distance && center_distance > inner_limit))
					continue;
				point2f obstacle_direction;
				vector2d_from_points2d(&circle_center, &obstacle->center, &obstacle_direction);
				vector2f_normalize_in_place(&obstacle_direction);
				bool is_ahead = dot_product2d((vector2f const *)&obstacle_direction, (vector2f const *)facing) >= 0.0f;
				real left_cosine = dot_product2d((vector2f const *)&obstacle_direction, (vector2f const *)left);
				real left_angle = arccosine_clamped(left_cosine > 1.0 ? 1.0 : left_cosine < -1.0 ? -1.0 : left_cosine);
				real obstacle_angle;
				if (turn->uses_left_circle)
					obstacle_angle = is_ahead ? 3.1415927410125732f - left_angle : left_angle + 3.1415927410125732f;
				else
					obstacle_angle = !is_ahead ? 6.2831854820251465f - left_angle : left_angle;
				real overlap;
				if (turn->arc_angle > 0.0 ? turn->arc_angle > obstacle_angle :
					obstacle_angle > turn->arc_angle + 6.2831854820251465f)
					overlap = turn_radius > center_distance ? center_distance - inner_limit : outer_limit - center_distance;
				else
				{
					point2f end_direction;
					if (turn->uses_left_circle)
					{
						real end_angle = turn->arc_angle + 3.1415927410125732f;
						rot2d_sc((point2f const *)left, sinf(end_angle), cosf(end_angle), &end_direction);
					}
					else
					{
						rot2d_sc((point2f const *)left, sinf(-turn->arc_angle), cosf(-turn->arc_angle), &end_direction);
					}
					point2f arc_end;
					point2f_offset_along_vector(&circle_center, turn_radius, &end_direction, &arc_end);
					vector2d_from_points2d(&obstacle->center, &arc_end, &arc_end);
					overlap = clearance + obstacle->radius - magnitude2d((vector2f const *)&arc_end);
					if (!(overlap > 0.0f))
						continue;
				}
				overlap /= clearance;
				if (worst_index == NONE || overlap > worst_overlap)
				{
					worst_index = obstacle_index;
					worst_overlap = overlap;
				}
			}
			if (worst_index != NONE)
			{
				is_clear = false;
				if (worst_overlap > 1.0)
					turn->score = 0.0f;
				else
					turn->score *= 1.0f - worst_overlap;
			}
		}
		return is_clear;
	}
	return true;
}

union vector2f;
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);
extern vector2f *g_real_math_unit_i2d;
real vector3f_normalize_get_length(vector3f *vector);
real normalize2d(point2f *vector);
point3f *object_get_world_position(long object_index, point3f *result);
void actor_update_path_location(long actor_index);
bool actor_has_reached_waypoint(long actor_index, long object_index, point3f const *point, real distance,
	bool *last_out, bool *direction_valid_out, vector3f *direction_out);
bool actor_build_path_settings(long actor_index, s_path_settings *settings);
void obstacle_list_group(s_obstacle_list *list, real radius);
void __stdcall obstacle_list_collect_nearby(long actor_index, byte flags, s_path_settings const *settings,
	s_obstacle_list *obstacles, s_obstacle_list *blocking_obstacles, point3f const *position, real radius, vector3f const *direction,
	vector3f const *previous_direction, long unit_index, long ignore_index);
real actor_get_turn_adjustment(long actor_index, long object_index, short type, point2f const *target,
	point2f const *origin, point2f const *facing, s_obstacle_list const *obstacles);
real actor_get_path_speed_scale(long actor_index, long object_index, point2f const *position, vector2f const *path_direction,
	vector2f const *facing, vector2f const *desired, vector2f const *next_direction, real distance, bool ignore_facing);

// Flattens a direction onto the ground plane and makes it unit length, unless it is shorter than 0.0001
// there.
__forceinline void vector3f_normalize_horizontal(vector3f *vector)
{
	vector->k = 0.0f;
	real length = (real)sqrt(vector->i * vector->i + vector->j * vector->j);
	if (!(0.0001f > fabs(length)))
	{
		real inverse_length = 1.0f / length;
		vector->i *= inverse_length;
		vector->j *= inverse_length;
		vector->k *= inverse_length;
	}
}

// Steers a vehicle along a turn. While the actor cannot update its path, the last turn goes on until the
// vehicle nearly faces its exit direction or is past it. Otherwise it takes the best clear candidate; the
// one of the last tick gets a quarter more score, and one that is not clear may still win with its lowered
// score. Without any turn the vehicle stops and reports that it is blocked.
// @retail 0x29a190
void actor_vehicle_steer_by_arc(long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, real *throttle_out, bool *is_blocked_out, bool *reached_waypoint, short pass)
{
	byte *actor = (byte *)actor_get(actor_index);
	s_slot_object_view *object = object_get(object_index);
	s_actor_vehicle_turn_settings const *settings = (s_actor_vehicle_turn_settings const *)actor_get_character_vehicle_entry(actor_index, *(long *)object);
	bool has_next_direction = false;
	bool is_last_waypoint = false;
	if (pass == 0)
	{
		real const *local_rate = (real const *)(actor + 0x670);
		*(real *)(actor + 0x674) = *local_rate;
	}
	vector3f const *facing_axis = (vector3f const *)(actor + 0x290);
	vector3f heading = *facing_axis;
	bool *local_turning = (bool *)(actor + 0x6d1);
	*local_turning = false;
	vector3f_normalize_horizontal(&heading);
	point2f const *axis = (point2f const *)g_real_math_unit_i2d;
	real heading_angle = vector2f_signed_angle_between((vector2f const *)axis, (vector2f const *)&heading);
	if (!*(bool *)(actor + 0x5d0) || *(bool *)(actor + 0x5d2) || !settings)
	{
		*(real *)(actor + 0x670) = 0.0f;
		*(bool *)(actor + 0x678) = false;
	}
	else
	{
		point3f position;
		object_get_world_position(object_index, &position);
		real circle_radius = settings->turn_radius;
		real distance = (real)sqrt(waypoint_offset->i * waypoint_offset->i + waypoint_offset->j * waypoint_offset->j + waypoint_offset->k * waypoint_offset->k);
		actor_update_path_location(actor_index);
		vector3f next_direction;
		if (actor_has_reached_waypoint(actor_index, object_index, &position, distance, &is_last_waypoint, &has_next_direction, &next_direction))
		{
			*reached_waypoint = true;
		}
		else
		{
			if (has_next_direction)
			{
				next_direction.k = 0.0f;
				if (vector3f_normalize_get_length(&next_direction) == 0.0f)
					has_next_direction = false;
			}
			vector3f left = {-heading.j, heading.i, 0.0f};
			s_obstacle_list obstacle_list;
			s_obstacle_list *obstacles = &obstacle_list;
			s_path_settings path_settings;
			if (*(bool *)(actor + 0x478))
				obstacles = NULL;
			else
			{
				actor_build_path_settings(actor_index, &path_settings);
				obstacle_list.group_count = 0;
				obstacle_list.count = 0;
				obstacle_list.flag0_count = 0;
				obstacle_list.flag3_count = 0;
				*(short *)obstacle_list.unknown08 = 0;
				obstacle_list_collect_nearby(actor_index, true, &path_settings, &obstacle_list, 0, &position, circle_radius * 3.0f, waypoint_offset, 0, object_index, NONE);
				obstacle_list_group(&obstacle_list, *(real *)((byte const *)settings + 0x14));
			}
			s_actor_vehicle_turn *turn = (s_actor_vehicle_turn *)(actor + 0x654);
			bool needs_new_turn = true;
			bool has_turn = true;
			if (!*(bool *)(actor + 0x40) && *(bool *)(actor + 0x678))
			{
				real exit_alignment = dot_product2d((vector2f const *)&turn->exit_direction, (vector2f const *)&heading);
				if (!(exit_alignment > 0.0f))
					needs_new_turn = false;
				else if (!(exit_alignment > 0.93f))
				{
					bool exit_is_left = dot_product2d((vector2f const *)&turn->exit_direction, (vector2f const *)&left) > 0.0f;
					if (turn->uses_left_circle)
						needs_new_turn = (turn->arc_angle > 0.0f && !exit_is_left) || (turn->arc_angle < 0.0f && exit_is_left);
					else
						needs_new_turn = (turn->arc_angle > 0.0f && exit_is_left) || (turn->arc_angle < 0.0f && !exit_is_left);
				}
			}
			if (needs_new_turn)
			{
				actor_vehicle_generate_turns(actor_index, object_index, settings, (point2f *)&heading, (point2f *)&left,
					has_next_direction ? (point2f *)&next_direction : NULL, circle_radius, (point2f *)&position, (point2f const *)waypoint_offset);
				short previous_candidate = *(short *)(actor + 0x66c);
				if (previous_candidate >= 0 && previous_candidate < g_actor_vehicle_turn_candidate_count)
					g_actor_vehicle_turn_candidates[previous_candidate].score *= 1.25f;
				short rejected_mask = 0;
				has_turn = false;
				for (;;)
				{
					short best_candidate = NONE;
					real best_score = 0.0f;
					for (short candidate = 0; candidate < g_actor_vehicle_turn_candidate_count; candidate++)
					{
						if (g_actor_vehicle_turn_candidates[candidate].score > best_score)
						{
							best_score = g_actor_vehicle_turn_candidates[candidate].score;
							best_candidate = candidate;
						}
					}
					if (best_candidate == NONE)
						break;
					if (rejected_mask & (1 << best_candidate))
					{
						if (!(g_actor_vehicle_turn_candidates[best_candidate].score > 0.0f))
							break;
						has_turn = true;
					}
					if (actor_vehicle_is_turn_clear(actor_index, &g_actor_vehicle_turn_candidates[best_candidate], settings, &position,
						&heading, &left, circle_radius, (s_vehicle_turn_obstacles const *)obstacles))
						has_turn = true;
					else
					{
						rejected_mask |= 1 << best_candidate;
						if (!has_turn)
							continue;
					}
					turn->uses_left_circle = g_actor_vehicle_turn_candidates[best_candidate].uses_left_circle;
					turn->ends_moving_away = g_actor_vehicle_turn_candidates[best_candidate].ends_moving_away;
					turn->arc_angle = g_actor_vehicle_turn_candidates[best_candidate].arc_angle;
					turn->score = g_actor_vehicle_turn_candidates[best_candidate].score;
					turn->exit_direction = g_actor_vehicle_turn_candidates[best_candidate].exit_direction;
					turn->candidate_index = g_actor_vehicle_turn_candidates[best_candidate].candidate_index;
					*(bool *)(actor + 0x678) = true;
					break;
				}
			}
			else
			{
				if (turn->uses_left_circle)
					turn->arc_angle -= heading_angle - *(real *)(actor + 0x668);
				else
					turn->arc_angle += heading_angle - *(real *)(actor + 0x668);
				turn->arc_angle = -3.1415927410125732f > turn->arc_angle ? -3.1415927410125732f :
					(turn->arc_angle > 3.1415927410125732f ? 3.1415927410125732f : turn->arc_angle);
			}
			if (has_turn)
			{
				real turn_adjustment = 0.0f;
				if (has_next_direction && turn->arc_angle > 0.0f && !turn->ends_moving_away)
				{
					long path_offset = *(char *)(actor + 0x53a) * 0x1c;
					turn_adjustment = actor_get_turn_adjustment(actor_index, object_index, (short)!is_last_waypoint,
						(point2f const *)(actor + 0x548 + path_offset),
						(point2f const *)&position, (point2f const *)&next_direction, obstacles);
				}
				real maximum_steering = *(real *)((byte const *)settings + 0x30) * 0.01745329238474369f;
				real steering_scale = *(real *)((byte const *)settings + 0x38);
				real steering_angle;
				if (turn->uses_left_circle)
				{
					steering_angle = (turn_adjustment + turn->arc_angle) * steering_scale;
					if (turn->arc_angle < 0.0f && turn->ends_moving_away)
						steering_angle = -maximum_steering;
				}
				else
				{
					steering_angle = (turn_adjustment - turn->arc_angle) * steering_scale;
					if (turn->arc_angle < 0.0f && turn->ends_moving_away)
						steering_angle = maximum_steering;
				}
				if (-maximum_steering > steering_angle)
					steering_angle = -maximum_steering;
				else if (steering_angle > maximum_steering)
					steering_angle = maximum_steering;
				real sine = (real)sin(steering_angle);
				real cosine = (real)cos(steering_angle);
				facing_out->k = 0.0f;
				facing_out->i = heading.i * cosine - sine * heading.j;
				facing_out->j = sine * heading.i + cosine * heading.j;
				if (vector3f_normalize_get_length(facing_out) == 0.0f)
					*facing_out = *facing_axis;
				real speed_scale;
				if (turn->arc_angle >= 0.0f)
				{
					point2f path_direction = *(point2f const *)waypoint_offset;
					normalize2d(&path_direction);
					speed_scale = actor_get_path_speed_scale(actor_index, object_index, (point2f *)&position, (vector2f *)&path_direction,
						(vector2f *)facing_out, (vector2f *)&heading, has_next_direction ? (vector2f *)&next_direction : NULL, distance, false);
				}
				else
					speed_scale = -1.0f;
				vector3f const *velocity = (vector3f const *)((byte *)object + 0x88);
				real heading_speed = velocity->j * heading.j;
				heading_speed += velocity->k * heading.k;
				heading_speed += velocity->i * heading.i;
				real full_throttle_speed = *(real *)((byte const *)settings + 0x68);
				real correction_gain;
				if (full_throttle_speed > 0.0f)
					correction_gain = *(real *)((byte const *)settings + 0x6c);
				else
				{
					correction_gain = 4.019999980926514f;
					full_throttle_speed = 6.0f;
				}
				real throttle = (speed_scale - heading_speed / full_throttle_speed) * correction_gain + speed_scale;
				if (throttle > 0.0f && *(real *)((byte const *)settings + 0x60) > 0.0f)
				{
					real throttle_change = throttle - *(real *)(actor + 0x674);
					if (throttle_change > *(real *)((byte const *)settings + 0x60))
						throttle_change = *(real *)((byte const *)settings + 0x60);
					throttle = *(real *)(actor + 0x674) + throttle_change;
				}
				*(real *)(actor + 0x670) = 0.0f > throttle ? 0.0f : throttle;
				*throttle_out = throttle;
				*throttle_out = *throttle_out > *(real *)((byte const *)settings + 0x50) ?
					*(real *)((byte const *)settings + 0x50) :
					(-*(real *)((byte const *)settings + 0x50) > *throttle_out ?
						-*(real *)((byte const *)settings + 0x50) : *throttle_out);
				*throttle_out = *throttle_out > 1.0f ? 1.0f : (-1.0f > *throttle_out ? -1.0f : *throttle_out);
				*is_blocked_out = false;
			}
			else
			{
				*(bool *)(actor + 0x5d0) = false;
				*(short *)(actor + 0x5d6) = 0;
				*local_turning = false;
				*is_blocked_out = true;
			}
			*movement_axis_out = 0;
		}
	}
	*(real *)(actor + 0x668) = heading_angle;
}
