// @flags /O2 /arch:SSE /Gr
/* Computes a flying character's motion and chooses its movement animation.
   Start at character_physics_compute_flight_velocity for speed and direction,
   character_physics_steer_flight for turning and banking, and character_physics_orient_flyer
   for the body's axes and recovery after a fall. */

#include "angles.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "real_math_types.h"
#include "character_physics_flight.h"
#include <math.h>
#include "slot_handler.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "biped_lunge_and_ragdoll.h"
#include "vector_basis_and_quaternion.h"
#include "vector_magnitudes.h"
#include "unit_object_type.h"
#include "character_physics_records.h"
#include "object_tag_definitions.h"

#define k_flight_recovery_seconds 1.5f
#define k_flight_turn_bank_scale 3.3333333f /* how strongly a requested turn counts toward the bank angle */
#define k_pi 3.1415927f

#define k_flight_animation_control_threshold 0.0001f
#define k_flight_rest_speed_squared 0.25f /* (world units per second) squared */
#define k_flight_rest_control_squared 0.0001f
#define k_flight_maximum_right_bank_scale 1.5f
#define k_flight_bank_target_threshold 0.001f /* radians */

// Scales the requested flight velocity and converts it to world space. The velocity changes by at most
// the acceleration times the tick duration. Each call also counts down one tick of flight recovery.
// @retail 0x1fa810
void __stdcall character_physics_compute_flight_velocity(long *ticks, s_biped_physics_move *out, s_biped_movement_input const *state)
{
	vector3f left;
	vector3f up;
	vector3f forward;
	axes_from_forward_and_up(&state->forward, g_real_math_up3d, &forward, &left, &up);
	vector3f target;
	vector3f_scale(&state->velocity, state->scale, &target);
	vector3f desired;
	vector3f_scale(&state->forward, target.i, &desired);
	desired.i += target.j * left.i;
	desired.j += target.j * left.j;
	desired.k += target.j * left.k;
	desired.i += target.k * up.i;
	desired.j += target.k * up.j;
	desired.k += target.k * up.k;
	vector3f offset;
	offset.i = desired.i - state->body_velocity.i;
	offset.j = desired.j - state->body_velocity.j;
	offset.k = desired.k - state->body_velocity.k;
	vector3f normalized = offset;
	real length = normalize3d(&normalized);
	real step = g_game_time_globals->seconds_per_tick * state->acceleration;
	vector3f motion;
	if (length > step)
		vector3f_scale(&normalized, step, &motion);
	else
		motion = offset;
	vector3f_add(&motion, &state->body_velocity, &out->velocity);
	*ticks = *ticks - 1 < 0 ? 0 : *ticks - 1;
}

// Chooses the direction of the flight animation from the stronger of the two horizontal controls.
// Forward (i) wins a tie with left (j). Neither axis triggers a move at the threshold itself.
// @retail 0x1faeb0
void character_physics_select_flight_direction(s_biped_movement_input const *input, s_biped_physics_move *result)
{
	result->direction = _movement_direction_idle;
	if (fabs(input->control.i) < fabs(input->control.j))
	{
		if (input->control.j < -k_flight_animation_control_threshold)
			result->direction = _movement_direction_right;
		else if (input->control.j > k_flight_animation_control_threshold)
			result->direction = _movement_direction_left;
	}
	else
	{
		if (input->control.i < -k_flight_animation_control_threshold)
			result->direction = _movement_direction_back;
		else if (input->control.i > k_flight_animation_control_threshold)
			result->direction = _movement_direction_forward;
	}
}

/* the recovery of a flying character: the ticks left, and the angular velocity of its turn upright */
struct s_character_flight_recovery
{
	long ticks;
	vector3f angular_velocity; /* the axis of the turn, its length in radians per second */
};

// Gives a flying character 1.5 seconds to right itself after a fall, starting without angular velocity.
// @retail 0x1faf30
void character_physics_start_flight_recovery(s_character_flight_recovery *timer)
{
	timer->ticks = real_to_long((real)g_game_time_globals->ticks_per_second * k_flight_recovery_seconds);
	timer->angular_velocity = *g_real_math_zero_vector3d;
}

// The angular velocity limit for the flight rest test: 2 degrees a second, in radians.
real g_character_physics_flight_rest_turn_rate = g_character_flight_rest_threshold;

/* Steers a flying biped or creature, updates its bank angle and always returns true.
   Vertical input adjusts the requested facing. At near rest with negligible input, the flyer
   targets its current heading if the facing dot product exceeds threshold.
   Forward input banks the flyer into the requested turn. Sidestepping also banks it.
   The last parameter holds the bank angle in radians, positive to the right. */
// @retail 0x1faf80
bool character_physics_steer_flight(long object_index, void const *settings_pointer, vector3f *facing, vector3f const *control,
	real threshold, real *bank_angle)
{
	/* object_get returns a slot view. The common object record names both velocities. */
	s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
	s_biped_movement_flying const *settings = (s_biped_movement_flying const *)settings_pointer;
	vector3f desired;
	/* A nearly stationary flyer can hold its heading despite a small difference in aim. */
	real speed_squared = object->linear_velocity.i * object->linear_velocity.i +
		object->linear_velocity.j * object->linear_velocity.j +
		object->linear_velocity.k * object->linear_velocity.k;
	real limit_squared = g_character_physics_flight_rest_turn_rate * g_character_physics_flight_rest_turn_rate;
	if (speed_squared < k_flight_rest_speed_squared &&
		object->angular_velocity.i * object->angular_velocity.i +
		object->angular_velocity.j * object->angular_velocity.j +
		object->angular_velocity.k * object->angular_velocity.k < limit_squared &&
		control->i * control->i + control->j * control->j + control->k * control->k < k_flight_rest_control_squared &&
		object->forward.k * facing->k + object->forward.j * facing->j + object->forward.i * facing->i > threshold)
		desired = object->forward;
	else
	{
		real vertical = settings->pitch_ratio * control->k;
		desired = *facing;
		if (vertical != 0.0f)
		{
			desired.k += vertical;
			if (vector3f_normalize_get_length(&desired) == 0.0f)
				desired = *facing;
		}
	}
	vector3f const *up = &object->up;
	vector3f *forward = &object->forward;
	/* The operand order matches the original's code. */
	vector3f right;
	right.i = forward->j * up->k - object->up.j * forward->k;
	right.j = up->i * forward->k - up->k * forward->i;
	right.k = up->j * forward->i - up->i * forward->j;
	real bank_scale = (facing->k * right.k + facing->j * right.j + facing->i * right.i) * k_flight_turn_bank_scale;
	bank_scale *= control->i;
	bank_scale -= control->j;
	/* Only the right bank target is capped at 1.5 times the configured angle. */
	if (bank_scale > k_flight_maximum_right_bank_scale)
		bank_scale = k_flight_maximum_right_bank_scale;
	real target = settings->bank_angle * bank_scale;
	/* A reversal uses the full apply time. As the bank approaches its target from the same
	   side, the timing shifts toward the decay time. */
	real fraction;
	if (*bank_angle * target <= 0.0f)
		fraction = 1.0f;
	else if ((target >= 0.0f ? target : -target) > k_flight_bank_target_threshold)
	{
		real ratio = *bank_angle / target;
		fraction = 1.0f - (ratio > 1.0f ? 1.0f : ratio);
	}
	else
		fraction = 0.0f;
	real bank_duration_ticks = ((1.0f - fraction) * settings->bank_decay_time + settings->bank_apply_time * fraction) *
		(real)g_game_time_globals->ticks_per_second;
	if (bank_duration_ticks > 0.0f)
		target = (target - *bank_angle) / bank_duration_ticks + *bank_angle;
	*bank_angle = target;
	real limits[4] = { -k_pi, k_pi, -k_half_pi, k_half_pi };
	/* Zero angular acceleration makes the turn immediate. */
	if (settings->angular_acceleration_maximum == 0.0f)
		*forward = desired;
	else
		unit_turn_direction_within_limits(NULL, forward, &desired, g_game_time_globals->seconds_per_tick,
			&object->angular_velocity, limits,
			settings->angular_velocity_maximum, settings->angular_acceleration_maximum);
	return true;
}

// Sets the flyer's orientation from its bank angle or turns it upright during recovery.
// During recovery, ticks points to an s_character_flight_recovery. Recovery ends when the rotation
// for this tick is zero.
// @retail 0x1faa20
void character_physics_orient_flyer(vector3f *forward, vector3f *up, byte const *state, long *ticks)
{
	if (*ticks > 0)
	{
		// Recovery turns the flyer's up direction toward world up.
		*up = ((s_biped_movement_input const *)state)->up;
		*forward = ((s_biped_movement_input const *)state)->forward;
		vector3f const *global_up = g_real_math_up3d;
		s_biped_movement const *settings = ((s_biped_movement_input const *)state)->definition;
		real limits[4] = { -k_pi, k_pi, -k_pi, k_pi };
		vector3f *velocity = &((s_character_flight_recovery *)ticks)->angular_velocity;
		unit_turn_direction_within_limits(NULL, up, global_up, g_game_time_globals->seconds_per_tick, velocity, limits,
			settings->flying_physics.angular_velocity_maximum, settings->flying_physics.angular_acceleration_maximum);
		vector3f axis = *velocity;
		real length = vector3f_normalize_get_length(&axis);
		real angle = length * g_game_time_globals->seconds_per_tick;
		real cosine = (real)cos(angle);
		real sine = (real)sin(angle);
		rotate_direction(up, &axis, sine, cosine);
		// The flyer keeps its heading perpendicular to its new up direction.
		vector3f offset;
		vector3f_scale(up, dot3f(up, forward), &offset);
		forward->i -= offset.i;
		forward->j -= offset.j;
		forward->k -= offset.k;
		if (vector3f_normalize_get_length(forward) == 0.0f)
		{
			*up = *g_real_math_up3d;
			*forward = *g_real_math_forward3d;
		}
		if (angle == 0.0f)
			*ticks = 0;
	}
	else
	{
		// The bank angle tilts the flyer about its forward axis.
		vector3f axis;
		cross3f(forward, g_real_math_up3d, &axis);
		vector3f base;
		cross3f(&axis, forward, &base);
		if (vector3f_normalize_get_length(&base) == 0.0f)
		{
			base = *g_real_math_forward3d;
			axis = *g_real_math_left3d;
		}
		real cosine = (real)cos(((s_biped_movement_input const *)state)->bank_angle);
		real sine = (real)sin(((s_biped_movement_input const *)state)->bank_angle);
		vector3f_scale(&base, cosine, &base);
		vector3f_normalize_get_length(&axis);
		up->i = axis.i * sine + base.i;
		up->j = axis.j * sine + base.j;
		up->k = axis.k * sine + base.k;
		vector3f_normalize_get_length(forward);
		vector3f offset;
		vector3f_scale(forward, dot3f(up, forward), &offset);
		up->i -= offset.i;
		up->j -= offset.j;
		up->k -= offset.k;
		vector3f_normalize_get_length(up);
	}
}
