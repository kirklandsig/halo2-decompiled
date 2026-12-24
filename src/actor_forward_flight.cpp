// @flags /O2 /Gr /arch:SSE
/* Vehicles that cannot hover steer toward the next waypoint and adjust their throttle to follow the path.
   actor_flight_movement.cpp handles vehicles that can hover. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include <math.h>
#include "point2f_normalize.h"

/* These settings come from the character's entry for this vehicle. */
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
long actor_choose_animation_mode(long actor_index);
bool actor_has_reached_waypoint(long actor_index, long object_index, point3f const *point, real distance,
	bool *last_out, bool *direction_valid_out, vector3f *direction_out);
real actor_get_path_speed_scale(long actor_index, long object_index, point2f const *position,
	vector2f const *path_direction, vector2f const *facing, vector2f const *desired,
	vector2f const *next_direction, real distance, bool ignore_facing);
point3f *object_get_world_position(long object_index, point3f *result);
real vector3f_normalize_get_length(vector3f *vector);
bool __stdcall actor_flight_avoid_obstacles(long actor_index, long object_index, vector3f *direction,
	vector3f *avoidance_out, real *speed_scale_out, real *urgency_out, bool uses_object_axes);
void actor_flight_turn_toward(long actor_index, long object_index, vector3f const *current_facing,
	vector3f const *desired_direction, real turn_scale, vector3f *facing_out);

/* Lengths below 0.0001 count as zero. */
PRIVATE __forceinline real vector3f_length_or_zero(vector3f vector)
{
	real length = (real)sqrt(vector.i * vector.i + vector.j * vector.j + vector.k * vector.k);
	if (fabs(length) < 0.0001f) length = 0.0f;
	return length;
}
PRIVATE inline real dot_product2d_components(vector2f const *a, real bi, real bj)
{
	real dot = a->i * bi;
	dot += a->j * bj;
	return dot;
}
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))

// When idle or at a waypoint, the vehicle replaces path_offset with a point two units straight ahead.
// It turns harder for nearby points off to the side and adjusts throttle to the path speed.
// Pass 0 saves the previous tick's turn angles and throttle for smoothing across all passes.
// @retail 0x29ab90
void __stdcall actor_update_forward_flight(long actor_index, long object_index, vector3f *path_offset,
	vector3f *facing_out, short *movement_axis_out, vector3f *throttle_out, bool *is_blocked_out, bool *reached_waypoint, short pass)
{
	byte *actor = (byte *)actor_get(actor_index);
	s_slot_object_view *object = object_get(object_index);
	s_actor_forward_flight_settings const *settings = (s_actor_forward_flight_settings const *)actor_get_character_vehicle_entry(actor_index, object->tag_index);
	*(bool *)(actor + 0x6d1) = false;
	if (!pass)
	{
		*(real *)(actor + 0x658) = *(real *)(actor + 0x65c);
		*(real *)(actor + 0x660) = *(real *)(actor + 0x664);
		*(vector3f *)(actor + 0x678) = *(vector3f *)(actor + 0x66c);
	}
	if (*(long *)(actor + 0x26c) == NONE)
		*(long *)(actor + 0x7fc) = actor_choose_animation_mode(actor_index);
	vector3f const *current_facing = (vector3f const *)(actor + 0x290);
	vector3f facing = *current_facing;
	vector3f throttle = *g_real_math_zero_vector3d;
	vector3f avoidance = *g_real_math_zero_vector3d;
	point3f position;
	object_get_world_position(object_index, &position);
	real distance = vector3f_length_or_zero(*path_offset);
	if (settings)
	{
		if (!*(bool *)(actor + 0x5d0) || *reached_waypoint)
			vector3f_scale(current_facing, 2.0f, path_offset);
		bool is_last_waypoint;
		bool has_next_direction;
		vector3f next_direction;
		if (actor_has_reached_waypoint(actor_index, object_index, &position, distance, &is_last_waypoint, &has_next_direction, &next_direction))
		{
			*reached_waypoint = true;
			vector3f_scale(current_facing, 2.0f, path_offset);
		}
		actor_update_path_location(actor_index);
		vector2f planar_direction = *(vector2f const *)path_offset;
		real planar_distance = planar_normalize((point2f *)&planar_direction);
		vector2f planar_forward = *(vector2f const *)current_facing;
		planar_normalize((point2f *)&planar_forward);
		facing = *path_offset;
		real speed_limit = 1.0f;
		real turn_urgency;
		actor_flight_avoid_obstacles(actor_index, object_index, &facing, &avoidance, &speed_limit, &turn_urgency, true);
		if (vector3f_normalize_get_length(&facing) == 0.0f) facing = *current_facing;
		real minimum_turn_scale = 0.05f;
		real turn_scale;
		if (*(real *)(actor + 0x47c) != 0.0f)
			turn_scale = *(real *)(actor + 0x47c);
		else
		{
			/* The turn scale falls with squared horizontal distance. The divisor stays at least 0.001,
			   and points behind the vehicle count as a right angle to its heading. */
			real divisor_or_speed = 0.001f;
			real distance_or_error = planar_distance * planar_distance;
			if (distance_or_error > divisor_or_speed) divisor_or_speed = distance_or_error;
			real scale_or_heading = settings->turn_distance * 0.5f;
			scale_or_heading *= scale_or_heading;
			scale_or_heading /= divisor_or_speed;
			scale_or_heading *= 0.5f;
			real alignment = dot_product2d_components(&planar_direction, planar_forward.i, planar_forward.j);
			real alignment_or_sign = alignment > 0.0f ? alignment : 0.0f;
			turn_scale = (1.0f - alignment_or_sign) * 0.5f;
			turn_scale = turn_scale * scale_or_heading * 4.0f;
		}
		if (settings->min_turn_scale > minimum_turn_scale) minimum_turn_scale = settings->min_turn_scale;
		turn_scale = PIN(turn_scale, minimum_turn_scale, 1.0f);
		if (!(turn_scale > turn_urgency)) turn_scale = turn_urgency;
		vector3f desired_direction = facing;
		actor_flight_turn_toward(actor_index, object_index, current_facing, &facing, turn_scale, &facing);
		*(real *)(actor + 0x668) = turn_scale;
		real speed_scale = settings->max_throttle;
		/* The speed calculation uses the horizontal heading after avoidance but before the turn limit. */
		vector2f scale_or_heading = *(vector2f const *)&desired_direction;
		planar_normalize((point2f *)&scale_or_heading);
		speed_scale *= actor_get_path_speed_scale(actor_index, object_index, (point2f const *)&position,
			&planar_direction, &scale_or_heading, &planar_forward, NULL, distance, false);
		*is_blocked_out = false;
		if (speed_scale > speed_limit) speed_scale = speed_limit;
		vector3f_scale(&g_matrix4x3_identity_transform.forward, speed_scale, &throttle);
		if (settings->full_throttle_speed > 0.0f)
		{
			vector3f const *object_velocity = &object->velocity;
			/* Compare throttle with forward speed as a fraction of full speed. The correction uses
			   the square root of the absolute error and keeps its sign. */
			real divisor_or_speed = object_velocity->k * current_facing->k + object_velocity->j * current_facing->j + object_velocity->i * current_facing->i;
			real distance_or_error = throttle.i - divisor_or_speed / settings->full_throttle_speed;
			long alignment_or_sign = distance_or_error < 0.0f ? -1 : 1;
			throttle.i = (real)(sqrt(fabs((double)distance_or_error)) * settings->throttle_correction_gain * alignment_or_sign + throttle.i);
		}
		vector3f_add(&throttle, &avoidance, &throttle);
		vector3f previous;
		vector3f_scale(&throttle, 1.0f - settings->throttle_smoothing, &throttle);
		vector3f_scale((vector3f const *)(actor + 0x678), settings->throttle_smoothing, &previous);
		vector3f_add(&previous, &throttle, &throttle);
		throttle.i = PIN(throttle.i, -1.0f, 1.0f);
		throttle.j = PIN(throttle.j, -1.0f, 1.0f);
		throttle.k = PIN(throttle.k, -1.0f, 1.0f);
		*(short *)(actor + 0x656) = NONE;
	}
	*(vector3f *)(actor + 0x66c) = throttle;
	*movement_axis_out = 0;
	*facing_out = facing;
	*throttle_out = throttle;
}
