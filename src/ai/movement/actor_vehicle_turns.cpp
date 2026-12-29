// @flags /O2 /arch:SSE /Gr
/* Drivers choose between forward and reverse arcs on two turning circles.
   One circle lies on each side of the vehicle and passes through it. The radius comes from the
   character's vehicle settings. An arc normally ends at a tangent point, where a straight line through
   the waypoint touches the circle. The vehicle can then leave the circle along that line.
   A waypoint too close to a circle's center gets quarter turns instead.
   Start at actor_vehicle_steer_by_arc near the end. It generates turns, compares their scores
   and checks the best candidates for clearance. The sign of the arc angle gives the direction
   of travel. A negative angle means reverse on either circle.
   The actor saves the chosen turn between path updates and uses the previous throttle
   to limit the rise in forward throttle. Strafing drivers also use actor_vehicle_is_turn_clear
   to decide when to switch from driving forward to moving sideways. */

#include "angles.h"
#include "bitstream_vectors.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "vehicle_tag_definition.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "slot_handler.h"
#include "path_sector_traces.h"
#include "path_obstacles_and_smoothing.h"
#include "actor_vehicle_turns.h"
#include "path_node_bindings.h"
#include "clamped_arccosine.h"
#include "new_hud_player_icon.h"
#include "vector_angle_and_perpendicular.h"
#include "actor_behavior_formation.h"
#include "vector_magnitudes.h"
#include "view_projection_and_weather.h"
#include "simulation_entity_create.h"
#include "ai_path_locations.h"
#include "actor_path_maneuvers.h"
#include "actor_path_settings.h"
#include <math.h>

enum
{
	_right_circle = 0,
	_left_circle = 1,
	k_turn_circle_count = 2,
	k_tangents_per_circle = 2,
	k_turns_per_tangent = 2,
	k_turn_candidate_count = k_turn_circle_count * k_tangents_per_circle * k_turns_per_tangent
};

#define k_turn_pi 3.1415927f
#define k_turn_steps_per_radian 1.2732395f
#define k_quarter_turn_score 1.0f
#define k_turn_initial_score 10.0f
#define k_turn_default_speed 15.0f
#define k_turn_speed_penalty 0.5f
#define k_turn_distance_penalty 0.033333335f
#define k_turn_away_multiplier 0.8f
#define k_turn_angle_penalty 0.2f
#define k_turn_alignment_bias 3.0f
#define k_turn_alignment_scale 0.25f
#define k_turn_blocked_side_multiplier 0.8f
#define k_turn_previous_bonus 1.25f
#define k_turn_exit_cosine 0.93f
#define k_turn_search_radii 3.0f

// Scores a candidate turn out of 10. Larger angles score less. Reverse turns and turns ending away
// from the waypoint lose more as forward speed, turn radius and distance from the circle center to
// the waypoint grow. Ending away costs another 20%. Facing opposite the desired exit halves the score.
// @retail 0x298c30
void actor_vehicle_score_turn(long object_index, s_character_vehicle_entry const *settings, real center_distance,
	real forward_speed, s_actor_vehicle_turn *turn, point2f const *next_direction)
{
	s_slot_object_view *object = object_get(object_index);
	bool is_reverse = turn->arc_angle < 0.0f;
	bool is_moving_forward = forward_speed > 0.0;
	real rating = k_turn_initial_score;
	real maximum_speed;
	if (object->type == _object_kind_vehicle)
	{
		maximum_speed =
			((s_vehicle_tag_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes)->speed.maximum;
		if (maximum_speed <= 0.0f)
			maximum_speed = k_turn_default_speed;
	}
	else
		maximum_speed = k_turn_default_speed;
	if ((is_reverse || turn->ends_moving_away) && is_moving_forward)
		rating /= (forward_speed / maximum_speed) * k_turn_speed_penalty + 1.0f;
	if (is_reverse || turn->ends_moving_away)
		rating /= settings->turn_radius * center_distance * k_turn_distance_penalty + 1.0f;
	if (turn->ends_moving_away)
		rating *= k_turn_away_multiplier;
	rating = (real)(rating / (fabs(turn->arc_angle) * k_turn_angle_penalty + 1.0f));
	if (next_direction)
		turn->score = (turn->exit_direction.y * next_direction->y +
			turn->exit_direction.x * next_direction->x + k_turn_alignment_bias) * rating * k_turn_alignment_scale;
	else
		turn->score = rating;
}

/* actor_vehicle_generate_turns stores up to four turns for each of the two circles. */
s_actor_vehicle_turn g_actor_vehicle_turn_candidates[k_turn_candidate_count];
short g_actor_vehicle_turn_candidate_count;

// Normalizes a planar direction and returns its original length even if too short to scale.
// Planar math takes the x and y of a point as the two components of a vector2f.
__forceinline real vector2f_normalize_in_place(point2f *vector)
{
	real length = (real)sqrt(vector->x * vector->x + vector->y * vector->y);
	if (!(k_real_epsilon > fabs(length)))
	{
		planar_scale((vector2f *)vector, 1.0f / length, (vector2f *)vector);
	}
	return length;
}

// Finds the point reached by moving the given distance along direction.
// The original compiler needs the force-inline declaration before the first call.
__forceinline void point2f_offset_along_vector(point2f const *point, real distance, point2f const *direction, point2f *result);

/* Returns the straight-line distance between two points in the plane.
   The distance calculation mixes precisions to match the original's code. */
static __forceinline real point2d_distance(point2f const *start, point2f const *end)
{
	double dx = (double)start->x - end->x;
	double dy = (double)start->y - end->y;
	long double distance = (real)sqrt(dy * dy + dx * dx);
	return (real)distance;
}

// Rotates the direction in the plane using the supplied sine and cosine.
static __forceinline void rotate_turn_direction(point2f const *direction, real sine, real cosine, point2f *result)
{
	point2f_set(result, cosine * direction->x - sine * direction->y, direction->y * cosine + direction->x * sine);
}

// Adds and scores one candidate and writes its final travel direction to travel_direction_out.
// The exit direction is where the vehicle faces. In reverse it travels the opposite way.
// The turn ends moving away if the final travel direction points away from the waypoint
// as seen from the start of the turn.
__forceinline void actor_vehicle_add_turn(bool on_left_circle, real const *angle, point2f const *tangent_direction,
	point2f const *target_direction, long object_index, s_character_vehicle_entry const *settings, real center_distance, real forward_speed,
	point2f const *next_direction, point2f *travel_direction_out)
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
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].ends_moving_away =
		travel_direction.y * target_direction->y + travel_direction.x * target_direction->x < 0.0f;
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction = *tangent_direction;
	actor_vehicle_score_turn(object_index, settings, center_distance, forward_speed,
		&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count], next_direction);
	g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].candidate_index = g_actor_vehicle_turn_candidate_count;
	g_actor_vehicle_turn_candidate_count++;
}

// Fills the candidate list with scored arcs on both circles and sets the candidate count.
// A waypoint outside a circle gives two tangent points, where straight lines through the waypoint touch it.
// Each point gets two arcs. For a waypoint on or inside the circle, both points lie at the same angle
// as the waypoint. If the waypoint is closer to the circle center than the configured minimum,
// use forward and reverse quarter turns instead. Both score 1 and neither counts as moving away.
// @retail 0x298d90
void actor_vehicle_generate_turns(long actor_index, long object_index, s_character_vehicle_entry const *settings, point2f const *facing,
	point2f const *left, point2f const *next_direction, real turn_radius, point2f const *position, point2f const *waypoint_offset)
{
	// The unused actor index is read through its address to match the original's code.
	long const *const actor_index_reference = &actor_index;
	long unused_actor_index = *actor_index_reference;
	(void)unused_actor_index;
	s_slot_object_view *object = object_get(object_index);
	point2f destination = { position->x + waypoint_offset->x, position->y + waypoint_offset->y };
	point2f target_direction = *waypoint_offset;
	vector2f_normalize_in_place(&target_direction);
	point2f travel_direction;

	// Place the circle centers one radius to either side of the vehicle.
	point2f circle_centers[k_turn_circle_count];
	real right_offset = -turn_radius;
	point2f_offset_along_vector(position, right_offset, left, &circle_centers[_right_circle]);
	point2f_offset_along_vector(position, turn_radius, left, &circle_centers[_left_circle]);
	bool target_is_ahead = target_direction.x * facing->x + target_direction.y * facing->y >= 0.0;
	point2f const *velocity = &object->velocity.xy;
	real forward_speed = velocity->y * facing->y + facing->x * velocity->x;
	g_actor_vehicle_turn_candidate_count = 0;
	for (short side = 0; side < k_turn_circle_count; side++)
	{
		point2f *circle_center = &circle_centers[side];
		bool on_left_circle = side == _left_circle;
		real center_distance = point2d_distance(&destination, circle_center);

		// Use quarter turns when the distance from the circle center to the waypoint
		// falls below the configured minimum for tangent turns.
		if (center_distance < settings->minimum_tangent_distance)
		{
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].arc_angle = k_half_pi;
			if (side == _right_circle)
			{
				real cosine = cosf(k_half_pi);
				real sine = sinf(-k_half_pi);
				point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction,
					cosine * facing->x - sine * facing->y, facing->x * sine + facing->y * cosine);
			}
			else
			{
				real cosine = cosf(k_half_pi);
				real sine = sinf(k_half_pi);
				point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction,
					cosine * facing->x - sine * facing->y, facing->x * sine + facing->y * cosine);
			}
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].uses_left_circle = on_left_circle;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].ends_moving_away = false;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].score = k_quarter_turn_score;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].candidate_index = g_actor_vehicle_turn_candidate_count;
			g_actor_vehicle_turn_candidate_count++;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].arc_angle = -k_half_pi;
			if (side == _right_circle)
			{
				real cosine = cosf(-k_half_pi);
				real sine = sinf(k_half_pi);
				point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction,
					cosine * facing->x - sine * facing->y, facing->x * sine + facing->y * cosine);
			}
			else
			{
				real cosine = cosf(-k_half_pi);
				real sine = sinf(-k_half_pi);
				point2f_set(&g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].exit_direction,
					cosine * facing->x - sine * facing->y, facing->x * sine + facing->y * cosine);
			}
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].uses_left_circle = on_left_circle;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].ends_moving_away = false;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].score = k_quarter_turn_score;
			g_actor_vehicle_turn_candidates[g_actor_vehicle_turn_candidate_count].candidate_index = g_actor_vehicle_turn_candidate_count;
			g_actor_vehicle_turn_candidate_count++;
		}
		else
		{
			// Find the angle from the radius toward the waypoint to either tangent point, or zero inside the circle.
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
			// Measure the arc from the vehicle to the radius toward the waypoint, going forward around the circle.
			// The vehicle sits at the left end of the right circle and at the right end of the left circle.
			real destination_arc;
			if (side != _right_circle)
				destination_arc = target_is_ahead ? k_turn_pi - left_angle : left_angle + k_turn_pi;
			else
				destination_arc = !target_is_ahead ? k_radians_per_turn - left_angle : left_angle;
			real tangent_arcs[k_tangents_per_circle];
			tangent_arcs[0] = destination_arc + tangent_angle;
			if (tangent_arcs[0] > k_radians_per_turn)
				tangent_arcs[0] -= k_radians_per_turn;
			tangent_arcs[1] = destination_arc - tangent_angle;

			// The opposite arc reaches the same tangent in the other gear, except that zero and a full positive turn
			// both count as forward.
			for (byte tangent_index = 0; tangent_index < k_tangents_per_circle; tangent_index++)
			{
				real opposite_arc = tangent_arcs[tangent_index] >= 0.0f ?
					tangent_arcs[tangent_index] - k_radians_per_turn : tangent_arcs[tangent_index] + k_radians_per_turn;
				point2f tangent_direction;
				if (side == _right_circle)
					rotate_turn_direction(facing, sinf(-opposite_arc), cosf(opposite_arc), &tangent_direction);
				else
					rotate_turn_direction(facing, sinf(opposite_arc), cosf(opposite_arc), &tangent_direction);
				actor_vehicle_add_turn(on_left_circle, &tangent_arcs[tangent_index], &tangent_direction, &target_direction,
					object_index, settings, center_distance, forward_speed, next_direction, &travel_direction);
				actor_vehicle_add_turn(on_left_circle, &opposite_arc, &tangent_direction, &target_direction,
					object_index, settings, center_distance, forward_speed, next_direction, &travel_direction);
			}
		}
	}
}

// Returns the pathfinding table for the loaded section of the level (structure BSP).
// Without a table it returns NULL and traces across sectors (patches of drivable ground) count as clear.
__forceinline s_pathfinding_data *pathfinding_get_active_table()
{
	s_pathfinding_data *pathfinding = NULL;
	if (g_loaded_level_section->pathfinding_count > 0)
		pathfinding = g_loaded_level_section->pathfinding;
	return pathfinding;
}

// Returns the distance and writes the unit direction. Below 0.0001 it returns zero and leaves
// the unscaled displacement in direction.
__forceinline real point3f_direction_and_distance(point3f const *from, point3f const *to, vector3f *direction)
{
	direction->i = to->x - from->x;
	direction->j = to->y - from->y;
	direction->k = to->z - from->z;
	real distance = (real)sqrt(direction->j * direction->j + (direction->i * direction->i + direction->k * direction->k));
	if (!(k_real_epsilon > fabs(distance)))
	{
		real inverse_distance = 1.0f / distance;
		vector3f_scale(direction, inverse_distance, direction);
	}
	else
		distance = 0.0f;
	return distance;
}

// Returns the straight-line distance between two points in space.
__forceinline real point3d_distance(point3f const *from, point3f const *to)
{
	real delta_x = from->x - to->x;
	real delta_y = from->y - to->y;
	real delta_z = from->z - to->z;
	return (real)sqrt(delta_x * delta_x + (delta_y * delta_y + (delta_z * delta_z)));
}

// Finds a point on the horizontal arc by rotating its starting offset from the circle center.
// result gets the point at the supplied height, which is the vehicle's.
// rotated gets the rotated offset, which the caller does not read.
__forceinline void actor_vehicle_sample_turn(point2f const *offset, real sine, real cosine,
	point3f const *center, real height, point2f *rotated, point3f *result)
{
	rotated->x = offset->x * cosine - offset->y * sine;
	rotated->y = offset->y * cosine + offset->x * sine;
	result->x = rotated->x + center->x;
	result->y = rotated->y + center->y;
	result->z = height;
}

// Offsets the point along the horizontal direction. A negative distance reverses the offset.
__forceinline void point2f_offset_along_vector(point2f const *point, real distance,
	point2f const *direction, point2f *result)
{
	result->x = distance * direction->x + point->x;
	result->y = distance * direction->y + point->y;
}

// Return true if the center and at least one side clear the turn without obstacle overlap.
// Skip testing and return true if the starting sector (a patch of drivable ground) is unknown.
// Blockages reduce the score. A blocked center or two blocked sides limit the arc to the blocked step
// but keep its exit direction.
// @retail 0x299460
bool actor_vehicle_is_turn_clear(long actor_index, s_actor_vehicle_turn *turn, s_character_vehicle_entry const *settings,
	point3f const *position, vector3f const *facing, vector3f const *left,
	real turn_radius, s_obstacle_list const *obstacle_list)
{
	bool is_clear = true;
	s_actor_view *actor = actor_get(actor_index);
	// The circles use only x and y of the world and path positions.
	point2f circle_center;
	if (turn->uses_left_circle)
	{
		point2f_offset_along_vector((point2f const *)position, turn_radius, &left->xy, &circle_center);
	}
	else
	{
		point2f_offset_along_vector((point2f const *)position, -turn_radius, &left->xy, &circle_center);
	}
	real clearance = settings->clearance_radius;

	// A binding ties a sector to a moving object, so its path can turn with the object.
	// Traces use path x and y, then world height after the start. Obstacles use world x and y.
	// Read actor->path_location.sector_index by byte displacement to keep the point
	// address calculation after the binding lookup.
	short binding_index = path_get_sector_binding_index(
		*(long *)((byte *)actor + (long)offsetof(s_actor_view, path_location.sector_index)));
	point3f *path_position = &actor->path_location.point.point;
	vector3f trace_direction;

	// trace_direction first holds the left axis in path coordinates, for the sideways traces and the starting points.
	// In the arc loop it points from one center point to the next. path_forward is converted but not read.
	vector3f path_forward;
	path_node_vector_from_world(binding_index, facing, &path_forward);
	path_node_vector_from_world(binding_index, left, &trace_direction);
	point3f path_circle_center;
	if (turn->uses_left_circle)
	{
		point2f_offset_along_vector((point2f const *)path_position, turn_radius,
			&trace_direction.xy, (point2f *)&path_circle_center);
	}
	else
	{
		real negative_turn_radius = -turn_radius;
		point2f_offset_along_vector((point2f const *)path_position, negative_turn_radius,
			&trace_direction.xy, (point2f *)&path_circle_center);
	}
	vector3f right;
	vector3f_scale(&trace_direction, -1.0f, &right);
	bool right_blocked = false;
	bool left_blocked = false;
	long middle_sector = actor->path_location.sector_index;
	if (middle_sector != NONE)
	{
		// Trace sideways to find each side's starting sector and available clearance without penalizing the turn.
		s_path_trace_result left_trace, right_trace, middle_trace;
		path_trace_sectors(pathfinding_get_active_table(), path_position, middle_sector, NONE,
			&trace_direction, clearance, NULL, &left_trace);
		long left_sector = left_trace.sector_index;
		path_trace_sectors(pathfinding_get_active_table(), path_position, middle_sector, NONE,
			&right, clearance, NULL, &right_trace);
		long right_sector = right_trace.sector_index;
		// The offsets lead from the circle center to the starting points of the left side, right side and center.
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
			real left_scale = left_trace.distance + turn_radius;
			real right_scale = turn_radius - right_trace.distance;
			real center_scale = turn_radius;
			planar_scale((vector2f const *)&trace_direction, left_scale, (vector2f *)&left_offset);
			planar_scale((vector2f const *)&trace_direction, right_scale, (vector2f *)&right_offset);
			planar_scale((vector2f const *)&trace_direction, center_scale, (vector2f *)&middle_offset);
		}
		point3f middle_point = *path_position;
		point3f left_point;
		point2f_offset_along_vector((point2f const *)path_position, left_trace.distance,
			&trace_direction.xy, (point2f *)&left_point);
		left_point.z = path_position->z;
		point3f right_point;
		real reverse_offset = -right_trace.distance;
		point2f_offset_along_vector((point2f const *)path_position, reverse_offset,
			&trace_direction.xy, (point2f *)&right_point);
		right_point.z = path_position->z;

		// Step up to 45 degrees at a time along the stored arc, which may already be shorter.
		short step_count = (short)ceil(fabs(turn->arc_angle) * k_turn_steps_per_radian);
		real angle_cosine;
		point2f rotated;
		point3f next_left_point, next_middle_point, next_right_point;
		for (short step = 1; step <= step_count; step++)
		{
			real step_angle = turn->arc_angle < 0.0f ? -step * k_quarter_pi : step * k_quarter_pi;
			if (step == step_count)
				step_angle = turn->arc_angle;
			if (!turn->uses_left_circle)
				step_angle *= -1.0f;
			real angle_sine = sinf(step_angle);
			angle_cosine = cosf(step_angle);
			if (!left_blocked)
				actor_vehicle_sample_turn(&left_offset, angle_sine, angle_cosine, &path_circle_center,
					position->z, &rotated, &next_left_point);
			actor_vehicle_sample_turn(&middle_offset, angle_sine, angle_cosine, &path_circle_center,
				position->z, &rotated, &next_middle_point);
			if (!right_blocked)
				actor_vehicle_sample_turn(&right_offset, angle_sine, angle_cosine, &path_circle_center,
					position->z, &rotated, &next_right_point);

			// All traces follow the center chord. Stop tracing a side after its first hit along the arc.
			real middle_distance = point3f_direction_and_distance(&middle_point, &next_middle_point, &trace_direction);
			if (!left_blocked)
			{
				real left_distance = point3d_distance(&left_point, &next_left_point);
				left_blocked = path_trace_sectors(pathfinding_get_active_table(), &left_point, left_sector, NONE,
					&trace_direction, left_distance, NULL, &left_trace);
				if (!left_blocked)
					left_sector = left_trace.sector_index;
				else
					turn->score *= k_turn_blocked_side_multiplier;
			}
			bool middle_blocked = path_trace_sectors(pathfinding_get_active_table(), &middle_point, middle_sector, NONE,
				&trace_direction, middle_distance, NULL, &middle_trace);
			if (!middle_blocked)
				middle_sector = middle_trace.sector_index;
			if (!right_blocked)
			{
				real right_distance = point3d_distance(&right_point, &next_right_point);
				right_blocked = path_trace_sectors(pathfinding_get_active_table(), &right_point, right_sector, NONE,
					&trace_direction, right_distance, NULL, &right_trace);
				if (!right_blocked)
					right_sector = right_trace.sector_index;
				else
					turn->score *= k_turn_blocked_side_multiplier;
			}

			// Keep the blocked step's angle and any side penalties from this step.
			// Multiply the score by the fraction of steps completed before the blockage.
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

		// The deepest overlap blocks an otherwise clear turn and reduces its score.
		// Bipeds controlled by hostile actors are skipped.
		if (is_clear && obstacle_list)
		{
			short worst_index = NONE;
			real worst_overlap = 0.0f;
			for (short obstacle_index = 0; obstacle_index < obstacle_list->count; obstacle_index++)
			{
				s_obstacle const *obstacle = &obstacle_list->obstacles[obstacle_index];
				s_slot_object_view *object = object_get(obstacle->object_index);
				if (object->type == _object_kind_biped)
				{
					long owner_index = object->actor_index;
					if (owner_index != NONE)
					{
						s_actor_view *owner = actor_get(owner_index);
						if (game_is_team_hostile(actor->team, owner->team))
							continue;
					}
				}

				// Reject circles that miss the band swept out by the vehicle.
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
				// Measure the arc from the vehicle to the obstacle, going forward around the circle.
				real obstacle_arc;
				if (turn->uses_left_circle)
					obstacle_arc = is_ahead ? k_turn_pi - left_angle : left_angle + k_turn_pi;
				else
					obstacle_arc = !is_ahead ? k_radians_per_turn - left_angle : left_angle;
				real overlap;
				if (turn->arc_angle > 0.0 ? turn->arc_angle > obstacle_arc :
					obstacle_arc > turn->arc_angle + k_radians_per_turn)
					overlap = turn_radius > center_distance ? center_distance - inner_limit : outer_limit - center_distance;
				else
				{
					// Outside the swept angle, test only the end of the turn.
					// After the subtraction, arc_end holds the vector from the obstacle center to that end.
					point2f end_direction;
					if (turn->uses_left_circle)
					{
						real end_angle = turn->arc_angle + k_turn_pi;
						rotate_turn_direction(&left->xy, sinf(end_angle), cosf(end_angle), &end_direction);
					}
					else
					{
						rotate_turn_direction(&left->xy, sinf(-turn->arc_angle), cosf(-turn->arc_angle), &end_direction);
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

// Sets the vertical component to zero and normalizes the horizontal vector.
// The horizontal component stays unscaled when it is too short to normalize.
__forceinline void vector3f_normalize_horizontal(vector3f *vector)
{
	vector->k = 0.0f;
	real length = (real)sqrt(vector->i * vector->i + vector->j * vector->j);
	if (!(k_real_epsilon > fabs(length)))
	{
		real inverse_length = 1.0f / length;
		vector->i *= inverse_length;
		vector->j *= inverse_length;
		vector->k *= inverse_length;
	}
}

// Chooses a forward or reverse turn and computes facing and throttle. A blocked turn can win.
// Between path updates, the driver keeps the turn while its exit direction points sideways or back.
// Once it points ahead, the driver chooses again when nearly aligned or past the exit.
// No positive score means a blocked path with facing and throttle unchanged. Arrival sets
// reached_waypoint and leaves the other outputs unchanged. Stopped movement, prior arrival or
// missing settings clear the saved turn and forward throttle without writing outputs.
// @retail 0x29a190
void actor_vehicle_steer_by_arc(long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, real *throttle_out, bool *is_blocked, bool *reached_waypoint, short pass)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *object = object_get(object_index);
	s_character_vehicle_entry const *settings = actor_get_character_vehicle_entry(actor_index, object->tag_index);
	bool has_next_direction = false;
	bool is_last_waypoint = false;

	// The caller steers again in the same tick after the vehicle reaches an intermediate waypoint.
	// All these passes limit increases from the same saved forward demand.
	if (pass == k_first_steering_pass)
	{
		real const *saved_throttle = &actor->arc_throttle;
		actor->previous_arc_throttle = *saved_throttle;
	}
	vector3f const *facing_axis = &actor->forward;
	vector3f heading = *facing_axis;
	bool *can_turn_freely = &actor->can_turn_freely;
	*can_turn_freely = false;
	vector3f_normalize_horizontal(&heading);
	vector2f const *axis = g_real_math_unit_i2d;
	real heading_angle = vector2f_signed_angle_between(axis, (vector2f const *)&heading);
	if (!actor->is_moving || actor->has_reached_waypoint || !settings)
	{
		actor->arc_throttle = 0.0f;
		actor->has_previous_turn = false;
	}
	else
	{
		// Check for arrival before planning another turn.
		point3f position;
		object_get_world_position(object_index, &position);
		real circle_radius = settings->turn_radius;
		real distance = (real)sqrt(waypoint_offset->i * waypoint_offset->i + waypoint_offset->j * waypoint_offset->j +
			waypoint_offset->k * waypoint_offset->k);
		actor_update_path_location(actor_index);
		vector3f next_direction;
		if (actor_has_reached_waypoint(actor_index, object_index, &position,
			distance, &is_last_waypoint, &has_next_direction, &next_direction))
		{
			*reached_waypoint = true;
		}
		else
		{
			// Favor turns that line up with the next segment or the requested final facing.
			if (has_next_direction)
			{
				next_direction.k = 0.0f;
				if (vector3f_normalize_get_length(&next_direction) == 0.0f)
					has_next_direction = false;
			}
			vector3f left = {-heading.j, heading.i, 0.0f};

			// Gather obstacles once for all candidate turns.
			s_obstacle_list obstacle_list;
			s_obstacle_list *obstacles = &obstacle_list;
			s_path_settings path_settings;
			if (actor->ignores_obstacles)
				obstacles = NULL;
			else
			{
				actor_build_path_settings(actor_index, &path_settings);
				obstacle_list.group_count = 0;
				obstacle_list.count = 0;
				obstacle_list.ignorable_count = 0;
				obstacle_list.destructible_count = 0;
				// The list initializer clears only the first short after the four counts.
				*(short *)obstacle_list.unknown08 = 0;
				obstacle_list_collect_nearby(actor_index, k_obstacle_collect_ignore, &path_settings, &obstacle_list, NULL,
					&position, circle_radius * k_turn_search_radii, waypoint_offset, NULL, object_index, NONE);
				obstacle_list_group(&obstacle_list, settings->clearance_radius);
			}
			s_actor_vehicle_turn *turn = &actor->vehicle_turn;
			bool needs_new_turn = true;
			bool has_turn = true;

			// Between path updates, keep turning while the planned exit faces sideways or back.
			// Once it faces ahead, choose again when nearly aligned or past the exit.
			if (!actor->can_update_path && actor->has_previous_turn)
			{
				real exit_alignment = dot_product2d((vector2f const *)&turn->exit_direction, (vector2f const *)&heading);
				if (!(exit_alignment > 0.0f))
					needs_new_turn = false;
				else if (!(exit_alignment > k_turn_exit_cosine))
				{
					// On a forward left turn, an exit to the right suggests we passed it. Reversing or changing circles
					// reverses the test.
					bool exit_is_left = dot_product2d((vector2f const *)&turn->exit_direction, (vector2f const *)&left) > 0.0f;
					if (turn->uses_left_circle)
						needs_new_turn = (turn->arc_angle > 0.0f && !exit_is_left) || (turn->arc_angle < 0.0f && exit_is_left);
					else
						needs_new_turn = (turn->arc_angle > 0.0f && exit_is_left) || (turn->arc_angle < 0.0f && !exit_is_left);
				}
			}
			if (needs_new_turn)
			{
				// Favor the previous index to discourage switching turns, even if the index now names a different arc.
				actor_vehicle_generate_turns(actor_index, object_index, settings, &heading.xy, &left.xy,
					has_next_direction ? &next_direction.xy : NULL, circle_radius,
					(point2f *)&position, &waypoint_offset->xy);
				short previous_candidate = actor->turn_candidate_index;
				if (previous_candidate >= 0 && previous_candidate < g_actor_vehicle_turn_candidate_count)
					g_actor_vehicle_turn_candidates[previous_candidate].score *= k_turn_previous_bonus;

				// Test the highest positive score. If a blocked turn wins again, retest and accept it either way.
				short penalized_mask = 0;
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
					if (penalized_mask & (1 << best_candidate))
					{
						if (!(g_actor_vehicle_turn_candidates[best_candidate].score > 0.0f))
							break;
						has_turn = true;
					}
					if (actor_vehicle_is_turn_clear(actor_index, &g_actor_vehicle_turn_candidates[best_candidate],
						settings, &position, &heading, &left, circle_radius, obstacles))
						has_turn = true;
					else
					{
						penalized_mask |= 1 << best_candidate;
						if (!has_turn)
							continue;
					}
					turn->uses_left_circle = g_actor_vehicle_turn_candidates[best_candidate].uses_left_circle;
					turn->ends_moving_away = g_actor_vehicle_turn_candidates[best_candidate].ends_moving_away;
					turn->arc_angle = g_actor_vehicle_turn_candidates[best_candidate].arc_angle;
					turn->score = g_actor_vehicle_turn_candidates[best_candidate].score;
					turn->exit_direction = g_actor_vehicle_turn_candidates[best_candidate].exit_direction;
					turn->candidate_index = g_actor_vehicle_turn_candidates[best_candidate].candidate_index;
					actor->has_previous_turn = true;
					break;
				}
			}
			else
			{
				// Subtract the turn already made, using the raw heading change even across the jump between pi and -pi.
				if (turn->uses_left_circle)
					turn->arc_angle -= heading_angle - actor->previous_heading;
				else
					turn->arc_angle += heading_angle - actor->previous_heading;
				turn->arc_angle = -k_turn_pi > turn->arc_angle ? -k_turn_pi :
					(turn->arc_angle > k_turn_pi ? k_turn_pi : turn->arc_angle);
			}
			if (has_turn)
			{
				// Adjust positive arcs toward the waypoint for exit facing. Reverse arcs ending away get full steering.
				real turn_adjustment = 0.0f;
				if (has_next_direction && turn->arc_angle > 0.0f && !turn->ends_moving_away)
				{
					// Use x and y only, with type 0 at the destination and 1 at intermediate waypoints.
					long path_index = actor->path_index;
					turn_adjustment = actor_get_turn_adjustment(actor_index, object_index, (short)!is_last_waypoint,
						(point2f const *)&actor->path_entries[path_index].point.point,
						(point2f const *)&position, &next_direction.xy, obstacles);
				}
				real maximum_steering = settings->maximum_yaw * k_radians_per_degree;
				real steering_scale = settings->yaw_scale;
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

				// Rotate the current heading by the limited steering angle.
				real sine = (real)sin(steering_angle);
				real cosine = (real)cos(steering_angle);
				facing_out->k = 0.0f;
				facing_out->i = heading.i * cosine - sine * heading.j;
				facing_out->j = sine * heading.i + cosine * heading.j;
				if (vector3f_normalize_get_length(facing_out) == 0.0f)
					*facing_out = *facing_axis;

				// Request full reverse or the path's forward speed before correction and throttle limits.
				real speed_scale;
				if (turn->arc_angle >= 0.0f)
				{
					point2f path_direction = waypoint_offset->xy;
					normalize2d(&path_direction);
					speed_scale = actor_get_path_speed_scale(actor_index, object_index, (point2f *)&position,
						(vector2f *)&path_direction, (vector2f *)facing_out, (vector2f *)&heading,
						has_next_direction ? (vector2f *)&next_direction : NULL, distance, false);
				}
				else
					speed_scale = -1.0f;
				vector3f const *velocity = &object->velocity;
				real heading_speed = velocity->j * heading.j;
				heading_speed += velocity->k * heading.k;
				heading_speed += velocity->i * heading.i;
				real full_throttle_speed = settings->full_throttle_speed;
				real correction_gain;
				if (full_throttle_speed > 0.0f)
					correction_gain = settings->correction_gain;
				else
				{
					correction_gain = k_default_throttle_correction_gain;
					full_throttle_speed = k_default_full_throttle_speed;
				}

				// Correct for measured speed. A positive rise limit applies only to positive demand.
				real throttle = (speed_scale - heading_speed / full_throttle_speed) * correction_gain + speed_scale;
				if (throttle > 0.0f && settings->maximum_throttle_increase > 0.0f)
				{
					real throttle_change = throttle - actor->previous_arc_throttle;
					if (throttle_change > settings->maximum_throttle_increase)
						throttle_change = settings->maximum_throttle_increase;
					throttle = actor->previous_arc_throttle + throttle_change;
				}

				// Save the forward demand before clamping the signed output.
				actor->arc_throttle = 0.0f > throttle ? 0.0f : throttle;
				*throttle_out = throttle;
				*throttle_out = *throttle_out > settings->maximum_throttle ?
					settings->maximum_throttle :
					(-settings->maximum_throttle > *throttle_out ?
						-settings->maximum_throttle : *throttle_out);
				*throttle_out = *throttle_out > 1.0f ? 1.0f : (-1.0f > *throttle_out ? -1.0f : *throttle_out);
				*is_blocked = false;
			}
			else
			{
				actor->is_moving = false;
				actor->movement_axis = _movement_axis_forward;
				*can_turn_freely = false;
				*is_blocked = true;
			}
			// Both gears use the forward axis. Negative throttle requests reverse.
			*movement_axis_out = _movement_axis_forward;
		}
	}
	actor->previous_heading = heading_angle;
}
