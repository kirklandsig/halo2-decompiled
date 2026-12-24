// @flags /O2 /Gr /arch:SSE
/* Actors and vehicles that can hover or fly forward use the next waypoint to choose a facing and
   throttle. Vehicles that cannot hover use actor_forward_flight.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include <math.h>

#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* Forward flight limits the desired pitch to 30 degrees when the heading has a horizontal part. */
real g_actor_flight_max_pitch_sine = 0.5f;

/* The character supplies these flight settings for each vehicle. */
struct s_actor_flight_settings
{
	byte field_0[0x14];
	real clearance_radius;
	byte field_18[4];
	real approach_radius;
	real turn_radius;
	byte field_24[0x20];
	real minimum_forward_distance;
	byte field_48[8];
	real base_speed_scale;
	byte field_54[0x10];
	real previous_throttle_weight;
	real reference_speed;
	real throttle_correction_gain;
};
long actor_choose_animation_mode(long actor_index);
bool actor_has_reached_waypoint(long actor_index, long object_index, point3f const *point, real distance,
	bool *last_out, bool *direction_valid_out, vector3f *direction_out);
real actor_get_path_speed_scale(long actor_index, long object_index, point2f const *position,
	vector2f const *path_direction, vector2f const *facing, vector2f const *desired,
	vector2f const *next_direction, real distance, bool ignore_facing);
point3f *object_get_world_position(long object_index, point3f *result);
real vector3f_normalize_get_length(vector3f *vector);
real normalize2d(point2f *vector);
bool __stdcall actor_flight_avoid_obstacles(long actor_index, long object_index, vector3f *direction,
	vector3f *avoidance_out, real *speed_scale_out, real *urgency_out, bool uses_object_axes);
void actor_flight_turn_toward(long actor_index, long object_index, vector3f const *current_facing,
	vector3f const *desired_direction, real turn_scale, vector3f *facing_out);
void actor_flight_choose_facing(long actor_index, long object_index, vector3f const *current_facing,
	vector3f const *fallback_direction, vector3f *facing_out);
void __stdcall actor_get_local_movement_direction(bool full_frame, vector3f const *vector, vector3f const *forward, vector3f *direction_out);
void __stdcall actor_transform_movement_input(long object_index, vector3f const *forward, vector3f *vector);
bool __stdcall unit_animation_blocks_new_action(long unit_index);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
void actor_set_boost(long actor_index, bool value);

PRIVATE __forceinline real actor_flight_clamp(real value, real minimum, real maximum)
{
	return minimum > value ? minimum : value > maximum ? maximum : value;
}

// Adds the square root of the error, with its sign and the gain of the settings, to the throttle.
PRIVATE __forceinline real actor_flight_correct_throttle(real throttle, real throttle_error, s_actor_flight_settings const *settings)
{
	long sign = throttle_error < 0.0f ? -1 : 1;
	return (real)(sqrt(fabs((double)throttle_error)) * sign * settings->throttle_correction_gain + throttle);
}

// Tells whether two unit vectors are within about 32 degrees of each other. The order of the sum matches the
// original's code.
static bool vectors_closely_aligned(vector3f const *velocity, vector3f const *direction)
{
	real alignment = velocity->k * direction->k;
	alignment += velocity->j * direction->j;
	alignment += velocity->i * direction->i;
	return alignment > 0.85f;
}

// The actor flies forward in mode 2 and hovers in mode 3 when it cannot turn toward the waypoint.
// Reaching a waypoint sets throttle to zero for this pass. The code tests mode 1 but never selects it.
// Actor bytes 0x654 and 0x655 record whether the actor is hovering and stopped, respectively.
// @retail 0x29bab0
void __stdcall actor_update_flight_movement(long actor_index, long object_index, vector3f const *path_offset,
	vector3f *facing_out, short *movement_axis_out, vector3f *throttle_out, bool *is_blocked_out, bool *reached_waypoint, short pass)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *object = object_get(object_index);
	long tag_index = object->tag_index;
	s_actor_flight_settings const *definition = (s_actor_flight_settings const *)actor_get_character_vehicle_entry(actor_index, tag_index);
	bool is_last_waypoint = false;
	actor->can_look_freely = false;
	/* Pass 0 saves the last turn angles and throttle for smoothing across all passes this tick. */
	if (!pass)
	{
		*(real *)((byte *)actor + 0x658) = *(real *)((byte *)actor + 0x65c);
		*(real *)((byte *)actor + 0x660) = *(real *)((byte *)actor + 0x664);
		*(vector3f *)((byte *)actor + 0x678) = *(vector3f *)((byte *)actor + 0x66c);
	}
	if (actor->vehicle_index == NONE)
		actor->animation_mode = actor_choose_animation_mode(actor_index);
	vector3f const *forward = &actor->forward;
	vector3f facing = *forward;
	vector3f throttle = *g_real_math_zero_vector3d;
	vector3f avoidance = *g_real_math_zero_vector3d;
	point3f position;
	object_get_world_position(object_index, &position);
	vector3f direction = *path_offset;
	real distance = normalize3d(&direction);
	if (!definition)
		*(bool *)((byte *)actor + 0x654) = false;
	else if (!actor->is_moving || *reached_waypoint)
	{
		*(bool *)((byte *)actor + 0x655) = true;
		*(bool *)((byte *)actor + 0x654) = false;
		actor_flight_choose_facing(actor_index, object_index, forward, NULL, &facing);
	}
	else
	{
		bool has_next_direction;
		vector3f next_direction;
		if (actor_has_reached_waypoint(actor_index, object_index, &position, distance, &is_last_waypoint, &has_next_direction, &next_direction))
		{
			*(bool *)((byte *)actor + 0x655) = true;
			*(bool *)((byte *)actor + 0x654) = false;
			*reached_waypoint = true;
			actor_flight_choose_facing(actor_index, object_index, forward, NULL, &facing);
		}
		else
		{
			actor_update_path_location(actor_index);
			vector3f target;
			vector3f_add((vector3f const *)&position, path_offset, &target);
			vector2f planar_direction = *(vector2f const *)path_offset;
			real planar_distance = normalize2d((point2f *)&planar_direction);
			vector2f planar_forward = *(vector2f const *)forward;
			normalize2d((point2f *)&planar_forward);
			real perpendicular = 0.0f - planar_forward.j;
			real half_range = definition->approach_radius;
			half_range *= 0.5;
			real clearance = 0.0f >= definition->clearance_radius ? object->bounds_radius : definition->clearance_radius;
			real speed_limit = 1.0f;
			bool can_turn;
			/* A hovering actor must face within about 8 degrees of the waypoint to resume forward flight.
			   Otherwise the point must be ahead or beyond the turn center. Inside the turning circle,
			   only an actor already flying forward may continue, and only if it can pass through.
			      For a waypoint that requires a stop, forward flight needs at least half the approach radius. */
			if (*(bool *)((byte *)actor + 0x654))
			{
				can_turn = !(planar_forward.i * planar_direction.i + planar_forward.j * planar_direction.j < 0.99) &&
					(actor->can_pass_through || !(half_range > planar_distance));
			}
			else
			{
				bool on_left = path_offset->i * perpendicular + path_offset->j * planar_forward.i > 0.0f;
				real radius = definition->turn_radius;
				point2f center;
				if (on_left)
				{
					center.x = position.x + perpendicular * radius;
					center.y = position.y + planar_forward.i * radius;
				}
				else
				{
					real negative_radius = -radius;
					center.x = position.x + perpendicular * negative_radius;
					center.y = position.y + planar_forward.i * negative_radius;
				}
				vector2f to_target;
				vector2d_from_points2d(&center, (point2f const *)&target, (point2f *)&to_target);
				if (radius > sqrt(to_target.j * to_target.j + to_target.i * to_target.i))
					can_turn = actor->flight_steering_mode == 2 && actor->can_pass_through;
				else
					can_turn = actor->can_pass_through || !(half_range > planar_distance);
				if (can_turn)
				{
					can_turn = dot_product2d((vector2f const *)path_offset, &planar_forward) > 0.0f;
					if (!can_turn)
					{
						vector2f delta;
						vector2d_from_points2d(&center, (point2f const *)&target, (point2f *)&delta);
						byte same_side = delta.j * planar_forward.i + delta.i * perpendicular > 0.0f;
						if (!on_left)
							same_side = !same_side;
						can_turn = same_side;
					}
				}
			}
			facing = *path_offset;
			short steering_mode;
			real turn_urgency;
			if (!(definition->minimum_forward_distance > planar_distance) && can_turn && !actor->has_facing_override && !*(bool *)((byte *)actor + 0x5d1))
			{
				/* Here turn_scale tells whether there is room to continue forward. */
				bool turn_scale = actor_flight_avoid_obstacles(actor_index, object_index, &facing, &avoidance, &speed_limit, &turn_urgency, true);
				*(bool *)((byte *)actor + 0x655) = false;
				if (!turn_scale)
				{
					steering_mode = 3;
					*(bool *)((byte *)actor + 0x654) = true;
				}
				else
				{
					steering_mode = 2;
					if (!actor->can_pass_through && definition->approach_radius > planar_distance)
					{
						/* Over the outer half of the approach radius, desired_facing levels the
						   requested heading as vertical throttle takes over. */
						real desired_facing = 1.0f - MIN(1.0f, (definition->approach_radius - planar_distance) / (definition->approach_radius - half_range));
						facing.k *= desired_facing;
					}
					if (vector3f_normalize_get_length(&facing) > 0.0f && fabs((double)facing.k) > g_actor_flight_max_pitch_sine)
					{
						/* Here desired_facing is the cosine of the steepest pitch. */
						real desired_facing = (real)sqrt(1.0f - g_actor_flight_max_pitch_sine * g_actor_flight_max_pitch_sine);
						if (normalize2d((point2f *)&facing) > 0.0f)
						{
							facing.i *= desired_facing;
							facing.j *= desired_facing;
							facing.k = actor_flight_clamp(facing.k, -g_actor_flight_max_pitch_sine, g_actor_flight_max_pitch_sine);
						}
					}
				}
				if (vector3f_normalize_get_length(&facing) == 0.0f) facing = *forward;
			}
			else
			{
				steering_mode = 3;
				*(bool *)((byte *)actor + 0x655) = false;
				*(bool *)((byte *)actor + 0x654) = true;
				if (clearance > planar_distance) facing = *forward;
				actor_flight_avoid_obstacles(actor_index, object_index, &facing, &avoidance, &speed_limit, &turn_urgency, false);
			}
			/* In forward flight the turn scale ranges from 0.05 to 1. Unless the actor overrides it,
			   the scale rises as the waypoint gets closer or farther off course. An obstacle ahead
			   can raise it even with an override. */
			real turn_scale = 0.0f;
			if (steering_mode == 2)
			{
				if (*(real *)((byte *)actor + 0x47c) != 0.0f)
					turn_scale = *(real *)((byte *)actor + 0x47c);
				else
				{
					/* Here desired_facing holds squared distance and planar_heading weights the turn
					   by inverse squared distance. The heading cosine in speed_scale stops at zero. */
					real desired_facing = MAX(planar_distance * planar_distance, 0.001f);
					real planar_heading = definition->approach_radius * 0.5f;
					planar_heading = (planar_heading * planar_heading) / desired_facing * 0.5f;
					real dot = dot_product2d_stepwise(&planar_forward, &planar_direction);
					real speed_scale = dot > 0.0f ? dot : 0.0f;
					turn_scale = (1.0f - speed_scale) * 0.5f;
					turn_scale *= planar_heading;
					turn_scale *= 4.0f;
				}
				turn_scale = actor_flight_clamp(turn_scale, 0.05f, 1.0f);
				if (!(turn_scale > turn_urgency)) turn_scale = turn_urgency;
			}
			else if (steering_mode == 1) turn_scale = 1.0f;
			vector3f const *up = (vector3f const *)object->up;
			/* Speed depends on the desired facing before the turn limit applies. */
			vector3f desired_facing = facing;
			if (steering_mode == 3)
				actor_flight_choose_facing(actor_index, object_index, forward, &facing, &facing);
			else
				actor_flight_turn_toward(actor_index, object_index, forward, &facing, turn_scale, &facing);
			*(real *)((byte *)actor + 0x668) = turn_scale;
			if (steering_mode == 1)
			{
				*is_blocked_out = false;
				*(bool *)((byte *)actor + 0x654) = true;
			}
			else
			{
				real speed_scale = definition->base_speed_scale;
				vector2f planar_heading = *(vector2f const *)&desired_facing;
				normalize2d((point2f *)&planar_heading);
				speed_scale *= actor_get_path_speed_scale(actor_index, object_index, (point2f const *)&position, &planar_direction, &planar_heading,
					&planar_forward, NULL, distance, steering_mode != 2);
				actor_get_local_movement_direction(true, &direction, forward, &throttle);
				if (steering_mode == 2)
				{
					*(bool *)((byte *)actor + 0x654) = false;
					throttle.i = 1.0f;
					throttle.j = 0.0f;
					if (definition->approach_radius > planar_distance)
					{
						throttle.k *= MIN(1.0f, (definition->approach_radius - planar_distance) / (definition->approach_radius - half_range));
					}
					else throttle.k = 0.0f;
					*is_blocked_out = false;
				}
				if (speed_scale > speed_limit) speed_scale = speed_limit;
				vector3f_scale(&throttle, speed_scale, &throttle);
				if (definition->reference_speed > 0.0f)
				{
					/* The cross product of up and forward is written out to match the original's code. */
					real side_i = up->k * forward->j;
					side_i = up->j * forward->k - side_i;
					real side_j = up->i;
					side_j *= forward->k;
					side_j = up->k * actor->forward.i - side_j;
					real side_k = up->j;
					side_k *= actor->forward.i;
					side_k = up->i * forward->j - side_k;
					vector3f side;
					vector3f_assign(&side, side_i, side_j, side_k);
					/* Velocity uses the forward, side and up axes. */
					vector3f frame_velocity = {
						dot3f(&object->velocity, forward),
						dot3f(&object->velocity, &side),
						dot3f(&object->velocity, up)
					};
					real inverse_time = 1.0f / definition->reference_speed;
					real forward_delta = throttle.i - inverse_time * frame_velocity.i;
					real side_delta = throttle.j - inverse_time * frame_velocity.j;
					real up_delta = throttle.k - inverse_time * frame_velocity.k;
					throttle.i = actor_flight_correct_throttle(throttle.i, forward_delta, definition);
					throttle.j = actor_flight_correct_throttle(throttle.j, side_delta, definition);
					throttle.k = actor_flight_correct_throttle(throttle.k, up_delta, definition);
				}
				throttle.i += avoidance.i;
				throttle.j += avoidance.j;
				throttle.k += avoidance.k;
				actor_transform_movement_input(object_index, &facing, &throttle);
				vector3f previous;
				vector3f_scale(&throttle, 1.0f - definition->previous_throttle_weight, &throttle);
				vector3f_scale((vector3f const *)((byte *)actor + 0x678), definition->previous_throttle_weight, &previous);
				vector3f_add(&previous, &throttle, &throttle);
				throttle.i = actor_flight_clamp(throttle.i, -1.0f, 1.0f);
				throttle.j = actor_flight_clamp(throttle.j, -1.0f, 1.0f);
				throttle.k = actor_flight_clamp(throttle.k, -1.0f, 1.0f);
			}
			if (actor->can_flight_boost && actor->is_moving && !unit_animation_blocks_new_action(object_index) && distance > 0.0f && (steering_mode == 2 || steering_mode == 3))
			{
				vector3f velocity;
				object_root_read_velocities(actor->unit_index, &velocity, NULL);
				if (vector3f_normalize_get_length(&velocity) > 0.0f && vectors_closely_aligned(&velocity, &direction))
					actor_set_boost(actor_index, true);
			}
			actor->flight_steering_mode = steering_mode;
		}
	}
	/* Reaching any nonfinal waypoint for a perch sets is_final_perch_approach for the next route. */
	if (*reached_waypoint && !is_last_waypoint && actor->goal_type == 6)
		*(bool *)((byte *)actor + 0x4bc) = true;
	*(vector3f *)((byte *)actor + 0x66c) = throttle;
	*movement_axis_out = 0;
	*facing_out = facing;
	*throttle_out = throttle;
}
