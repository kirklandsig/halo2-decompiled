// @flags /O2 /arch:SSE /Gr
/* Actors driving vehicles that can strafe steer and control throttle separately. On the first pass,
   they save the previous yaw and forward throttle at +0x654 and +0x658. The current yaw and nonnegative
   forward throttle before clamping are at +0x65c and +0x660. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "path_obstacles_and_smoothing.h"
#include "vector_magnitudes.h"
#include "path.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include <math.h>

real vector3f_normalize_get_length(vector3f *vector);
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);

/* The character sets yaw and yaw change per tick in degrees. Nonpositive limits default to 90 degrees
   of yaw and 360 degrees of change. Only a positive scale multiplies the requested yaw. */
struct s_actor_vehicle_yaw_limits
{
	byte field_0[0x30];
	real maximum_yaw;
	real maximum_yaw_change;
	real yaw_scale;
};

// Limits a control input to the range -1 to 1.
__forceinline real actor_vehicle_clamp_input(real input)
{
	if (-1.0f > input)
		return -1.0f;
	return input > 1.0f ? 1.0f : input;
}

// Rotates a direction about a unit axis by an angle in radians.
__forceinline void actor_vehicle_rotate_direction(vector3f const *direction, vector3f const *axis, real angle, vector3f *result)
{
	vector3f const *rotation_axis = axis;
	real sine = (real)sin(angle);
	real cosine = (real)cos(angle);
	real axis_scale = (rotation_axis->i * direction->i + direction->j * axis->j + axis->k * direction->k) * (1.0f - cosine);
	vector3f cross;
	cross.j = rotation_axis->i * direction->k - axis->k * direction->i;
	cross.k = direction->i * axis->j - rotation_axis->i * direction->j;
	result->i = rotation_axis->i * axis_scale + cosine * direction->i - (axis->k * direction->j - axis->j * direction->k) * sine;
	result->j = cosine * direction->j + axis_scale * axis->j - cross.j * sine;
	result->k = axis->k * axis_scale + cosine * direction->k - cross.k * sine;
}

// Turns the facing toward the desired direction. yaw_offset is a correction in radians added to the angle
// between them. The settings limit the angle and its change since the last tick.
// @retail 0x29c860
void actor_vehicle_turn_toward(long actor_index, long object_index, real yaw_offset, point2f const *current_facing,
	point2f const *desired_direction, vector3f *facing_out)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_vehicle_yaw_limits const *limits = (s_actor_vehicle_yaw_limits const *)actor_get_character_vehicle_entry(actor_index, *(long *)object_get(object_index));
	real desired_yaw = vector2f_signed_angle_between((vector2f const *)current_facing, (vector2f const *)desired_direction);
	desired_yaw += yaw_offset;
	if (limits->yaw_scale > 0.0f)
		desired_yaw *= limits->yaw_scale;
	real yaw_limit = limits->maximum_yaw > 0.0f ? limits->maximum_yaw * 0.01745329238474369f : 1.5707963705062866f;
	if (-yaw_limit > desired_yaw)
		desired_yaw = -yaw_limit;
	else if (desired_yaw > yaw_limit)
		desired_yaw = yaw_limit;
	yaw_offset = desired_yaw - *(real *)((byte *)actor + 0x654);
	yaw_limit = 6.2831854820251465f;
	if (limits->maximum_yaw_change > 0.0f)
		yaw_limit = limits->maximum_yaw_change * 0.01745329238474369f;
	if (-yaw_limit > yaw_offset)
		yaw_offset = -yaw_limit;
	else if (yaw_offset > yaw_limit)
		yaw_offset = yaw_limit;
	yaw_offset += *(real *)((byte *)actor + 0x654);
	vector3f turned_direction;
	vector3f flat_facing = { current_facing->x, current_facing->y, 0.0f };
	actor_vehicle_rotate_direction(&flat_facing, g_real_math_up3d, yaw_offset, &turned_direction);
	*(real *)((byte *)actor + 0x65c) = yaw_offset;
	*facing_out = turned_direction;
}

// Turns toward the horizontal direction of the movement aim (+0x5f8, valid when +0x5d1 is set), or else
// toward the actor's own forward direction.
// @retail 0x29cb10
void actor_vehicle_face_aim(long actor_index, long object_index, point2f const *current_facing, vector3f *facing_out)
{
	s_actor_view *actor = actor_get(actor_index);
	vector3f desired_direction;
	if (*(bool *)((byte *)actor + 0x5d1))
	{
		desired_direction = *(vector3f *)((byte *)actor + 0x5f8);
		desired_direction.k = 0.0f;
		if (vector3f_normalize_get_length(&desired_direction) != 0.0f)
			goto turn;
	}
	desired_direction = *(vector3f *)((byte *)actor + 0x290);
turn:
	actor_vehicle_turn_toward(actor_index, object_index, 0.0f, current_facing, (point2f *)&desired_direction, facing_out);
}

struct s_actor_vehicle_turn_settings;
struct s_vehicle_turn_obstacles;
/* The turn follows a circle beside the vehicle as in actor_vehicle_turns.cpp. */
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
real vector2f_angle_between(vector2f const *a, vector2f const *b);
bool actor_vehicle_is_turn_clear(long actor_index, s_actor_vehicle_turn *turn, s_actor_vehicle_turn_settings const *settings,
	point3f const *position, vector3f const *facing, vector3f const *left,
	real turn_radius, s_vehicle_turn_obstacles const *obstacle_list);

void actor_request_jump(long actor_index);
void actor_set_boost(long actor_index, bool value);

/* the planar vector split into its part along a forward direction (i) and its part to the left of it (j) */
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

// Flattens a direction onto the ground plane, makes it unit length and returns the length it had there.
__forceinline real actor_vehicle_normalize_heading(vector3f *heading)
{
	heading->k = 0.0f;
	return normalize3d(heading);
}

// Drives forward unless a separate aim or nearby goal requires a different facing, or the turn scores
// below 0.9 for clearance. In those cases the vehicle can strafe toward the waypoint while turning.
// @retail 0x29cbb0
void actor_update_strafing_vehicle(long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked_out, bool *reached_waypoint, short pass)
{
	byte *actor = (byte *)actor_get(actor_index);
	s_slot_object_view *object = object_get(object_index);
	long tag_index = *(long *)object;
	byte const *settings = (byte const *)actor_get_character_vehicle_entry(actor_index, tag_index);
	bool should_jump = false;
	bool has_next_direction = false;
	bool is_last_waypoint = true;
	vector3f direction;
	*(bool *)(actor + 0x6d1) = false;
	if (pass == 0)
	{
		*(real *)(actor + 0x654) = *(real *)(actor + 0x65c);
		*(real *)(actor + 0x658) = *(real *)(actor + 0x660);
	}
	if (object->type == 1)
	{
		// Airborne vehicles request a jump and stop driving. Below 0.7 traction, grounded vehicles
		// also request a jump and move into the lean if the up vector's vertical component is below 0.8.
		if (*(byte *)((byte *)object + 0x34c) > 0)
		{
			should_jump = true;
			*(bool *)(actor + 0x5d0) = false;
		}
		else if (0.7f > *(real *)((byte *)object + 0x370))
		{
			should_jump = true;
			if (0.8f > *(real *)((byte *)object + 0x84))
			{
				direction = *(vector3f *)((byte *)object + 0x7c);
				direction.k = 0.0f;
				if (vector3f_normalize_get_length(&direction) > 0.0f)
				{
					*(bool *)(actor + 0x5d0) = true;
					vector3f_scale(&direction, 3.0f, (vector3f *)(actor + 0x5ec));
				}
				else
					*(bool *)(actor + 0x5d0) = false;
			}
		}
	}
	point3f position;
	object_get_world_position(object_index, &position);
	vector3f forward = *(vector3f *)(actor + 0x290);
	if (actor_vehicle_normalize_heading(&forward) == 0.0f)
		forward = *g_real_math_forward3d;
	if (*(bool *)(actor + 0x44d))
		*(bool *)(actor + 0x6d2) = true;
	vector3f path_direction = *waypoint_offset;
	if (actor_vehicle_normalize_heading(&path_direction) == 0.0f)
		*(bool *)(actor + 0x5d0) = false;
	real distance = magnitude3d(waypoint_offset);
	vector3f throttle = *g_real_math_zero_vector3d;
	vector3f left = {-forward.j, forward.i, 0.0f};
	vector3f facing;
	copy_vector(&facing, &forward);
	if (!settings)
		*(real *)(actor + 0x660) = 0.0f;
	else if (*(bool *)(actor + 0x5d0) && !*(bool *)(actor + 0x5d2))
	{
		vector3f next_direction;
		bool arrived = actor_has_reached_waypoint(actor_index, object_index, &position, distance, &is_last_waypoint, &has_next_direction, &next_direction);
		if (arrived)
		{
			*(real *)(actor + 0x660) = 0.0f;
			actor_vehicle_face_aim(actor_index, object_index, (point2f *)&forward, &facing);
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
			real goal_facing_distance = *(real *)(settings + 0x44);
			bool faces_aim = *(bool *)(actor + 0x5d1);
			// Ignore aim when its horizontal projection along the path exceeds half the full distance.
			// For level travel and a horizontal aim this means an angle under 60 degrees.
			if (faces_aim && dot_product2d((vector2f const *)(actor + 0x5f8), (vector2f const *)waypoint_offset) / distance > 0.5)
				faces_aim = false;
			vector3f movement;
			short travel_mode;
			if (!faces_aim && !(goal_facing_distance > distance && *(bool *)(actor + 0x4d5)))
			{
				facing = *waypoint_offset;
				facing.k = 0.0f;
				if (vector3f_normalize_get_length(&facing) == 0.0f)
					copy_vector(&facing, (vector3f *)(actor + 0x290));
				travel_mode = 1;
			}
			else
			{
				direction = *waypoint_offset;
				travel_mode = 0;
				if (faces_aim)
					facing = *(vector3f *)(actor + 0x5f8);
				else if (*(bool *)(actor + 0x4d5))
					facing = *(vector3f *)(actor + 0x4d8);
				direction.k = 0.0f;
				facing.k = 0.0f;
				if (vector3f_normalize_get_length(&facing) == 0.0f)
					copy_vector(&facing, (vector3f *)(actor + 0x290));
				if (vector3f_normalize_get_length(&direction) == 0.0f)
					direction = facing;
				planar_vector_in_forward_frame(&direction, &forward, &movement);
				vector3f_normalize_get_length(&movement);
			}
			s_obstacle_list obstacle_list;
			s_obstacle_list *obstacles = &obstacle_list;
			bool ignore_obstacles = *(bool *)(actor + 0x478);
			if (ignore_obstacles)
				obstacles = NULL;
			else
			{
				s_path_settings path_settings;
				actor_build_path_settings(actor_index, &path_settings);
				obstacles->group_count = 0;
				obstacles->count = 0;
				obstacles->flag0_count = 0;
				obstacles->flag3_count = 0;
				*(short *)obstacles->unknown08 = 0;
				obstacle_list_collect_nearby(actor_index, true, &path_settings, &obstacle_list, 0, &position, 20.0f, waypoint_offset, 0, object_index, NONE);
				real group_radius = *(real *)(settings + 0x14);
				obstacle_list_group(&obstacle_list, group_radius);
			}
			if (travel_mode == 1)
			{
				actor_update_path_location(actor_index);
				if (*(bool *)(actor + 0x278) && *(long *)(actor + 0x28c) != NONE)
				{
					s_actor_vehicle_turn turn;
					real local_angle = vector2f_angle_between((vector2f *)&forward, (vector2f *)&path_direction);
					real side = dot_product2d((vector2f const *)&left, (vector2f const *)&path_direction);
					turn.uses_left_circle = side > 0.0f;
					turn.arc_angle = local_angle;
					turn.ends_moving_away = false;
					turn.score = 1.0f;
					turn.steering_state[10] = true;
					real turn_radius = *(real *)(settings + 0x20);
					actor_vehicle_is_turn_clear(actor_index, &turn, (s_actor_vehicle_turn_settings const *)settings, &position, &forward, &left,
						turn_radius, (s_vehicle_turn_obstacles const *)obstacles);
					if (0.9f > turn.score)
					{
						travel_mode = 0;
						planar_vector_in_forward_frame(&path_direction, &forward, &movement);
						vector3f_normalize_get_length(&movement);
						actor_set_boost(actor_index, false);
					}
				}
			}
			real turn_adjustment = 0.0f;
			if (has_next_direction && travel_mode == 1)
			{
				long path_index = *(char *)(actor + 0x53a);
				long path_offset = path_index * 0x1c;
				turn_adjustment = actor_get_turn_adjustment(actor_index, object_index, (short)!is_last_waypoint,
					(point2f const *)(actor + 0x548 + path_offset),
					(point2f const *)&position, (point2f const *)&next_direction, obstacles);
			}
			actor_vehicle_turn_toward(actor_index, object_index, turn_adjustment, (point2f *)&forward, (point2f *)&facing, &facing);
			real throttle_scale = 1.0f;
			if (travel_mode == 0)
				throttle = movement;
			else
			{
				real speed_scale = actor_get_path_speed_scale(actor_index, object_index, (point2f *)&position, (vector2f *)&path_direction,
					(vector2f *)&facing, (vector2f *)&forward, has_next_direction ? (vector2f *)&next_direction : NULL, distance, travel_mode != 1);
				real facing_speed = *(real *)((byte *)object + 0x90) * facing.k;
				facing_speed += *(real *)((byte *)object + 0x8c) * facing.j;
				facing_speed += *(real *)((byte *)object + 0x88) * facing.i;
				real full_throttle_speed = *(real *)(settings + 0x68);
				real correction_gain;
				if (full_throttle_speed > 0.0f)
					correction_gain = *(real *)(settings + 0x6c);
				else
				{
					correction_gain = 4.019999980926514f;
					full_throttle_speed = 6.0f;
				}
				throttle_scale = (speed_scale - facing_speed / full_throttle_speed) * correction_gain + speed_scale;
				if (throttle_scale > 0.0f && *(real *)(settings + 0x60) > 0.0f)
				{
					real throttle_change = throttle_scale - *(real *)(actor + 0x658);
					if (throttle_change > *(real *)(settings + 0x60))
						throttle_change = *(real *)(settings + 0x60);
					throttle_scale = *(real *)(actor + 0x658) + throttle_change;
				}
				real new_speed = 0.0f > throttle_scale ? 0.0f : throttle_scale;
				*(real *)(actor + 0x660) = new_speed;
				if (-*(real *)(settings + 0x50) > throttle_scale)
					throttle_scale = -*(real *)(settings + 0x50);
				else if (throttle_scale > *(real *)(settings + 0x50))
					throttle_scale = *(real *)(settings + 0x50);
				throttle.i = 1.0f;
			}
			throttle.i *= throttle_scale;
			throttle.j *= throttle_scale;
			throttle.k *= throttle_scale;
			throttle.i = actor_vehicle_clamp_input(throttle.i);
			throttle.j = actor_vehicle_clamp_input(throttle.j);
			throttle.k = actor_vehicle_clamp_input(throttle.k);
			*is_blocked_out = false;
			*(short *)(actor + 0x664) = travel_mode;
		}
	}
	else
	{
		*(real *)(actor + 0x660) = 0.0f;
		actor_vehicle_face_aim(actor_index, object_index, (point2f *)&forward, &facing);
	}
	*movement_axis_out = 0;
	copy_vector(facing_out, &facing);
	*throttle_out = throttle;
	if (*is_blocked_out || !*(bool *)(actor + 0x5d0))
		actor_set_boost(actor_index, false);
	if (should_jump)
		actor_request_jump(actor_index);
}
