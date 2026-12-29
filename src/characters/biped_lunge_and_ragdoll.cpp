// @flags /O2 /Ob1 /arch:SSE /Gr
// Computes a biped's melee lunge, a rush at the target, and the motion and support of a fallen body. A fallen
// biped moves as a single sphere until bipeds.cpp starts its ragdoll, the body of jointed parts. Its support is
// the ground or the platform under it.
// The carrier in the input is the object that may support the biped now. A lunge takes it as the platform.
// The platform in a fallen biped's state is the object whose node the biped follows once it is attached.
// Start at biped_lunge_update_velocity for lunges, biped_ragdoll_update_motion for fallen
// body motion and biped_ragdoll_update_support for ground contact.
// biped_ragdoll_can_start tests the contact history. Once the ragdoll starts, its age controls
// how quickly the joints tighten and the animation nodes line up with the bodies.
// rotate_direction also turns other characters in flight.

#include "biped_lunge_and_ragdoll.h"
#include "physlib_components.h"
#include "character_physics_records.h"
#include "object_tag_definitions.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_normalize.h"
#include <math.h>
#include <string.h>

#include "moving_platform_velocity.h"
#include "object_transforms.h"
#include "game_physlib_world.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "physlib_component_main_body.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "impacts.h"
#include "object_placement_flags.h"
#include "object_queries.h"
#include "physics_globals.h"
#include "vector_magnitudes.h"
#include "physics_part_tables.h"
#include "physlib_multisphere_query.h"
#include "value_limits.h"
#include "port_differences.h"
#include <float.h>
#include <xmmintrin.h>

// The contact query and the movement step pack their flags differently.
// No caller sets k_contact_skip_support. character_physics_initialize_contact_input leaves its bit clear.
enum
{
	k_contact_at_rest = k_contact_input_at_rest_flag,
	k_contact_was_airborne = k_contact_input_airborne_flag,
	k_contact_skip_support = 0x40,
	k_movement_at_rest = 1 << _movement_input_at_rest_bit,
	k_movement_airborne = k_movement_input_airborne_flag,
	k_movement_keep_axes = k_movement_input_rotation_unlocked_flag
};

enum
{
	_object_carries_objects_bit = 6,
	_object_prevents_platform_attachment_bit = 11,
	k_max_support_ticks = 254,
	k_fallen_sphere_count = 3,
	k_lunge_timeout_grace_ticks = 6,
	k_fast_lunge_extra_ticks = 7,
	k_lunge_extra_ticks = 1
};

/* Speed limits are in world units per second and distances in world units.
   The lunge converts speeds to distances per tick for acceleration and braking.
   It saves braking_speed in world units per tick. */
#define k_lunge_lead_speed_scale 1.5f
#define k_lunge_lead_fraction_per_speed 0.4f
#define k_lunge_residual_speed_scale 1.5
#define k_lunge_min_residual_speed 0.75
#define k_lunge_max_residual_speed 3.5
#define k_lunge_braking_fraction 0.25f
#define k_lunge_speed 8.0f
#define k_fast_lunge_speed 12.0f
#define k_lunge_step_fraction 0.375f
// The estimate allows two full steps for acceleration (1/3 + 2/3 + 1).
// The formula multiplies half a step by this factor.
#define k_lunge_acceleration_distance_factor 4.0f
#define k_lunge_minimum_step 0.001f
#define k_lunge_max_target_speed 2.5f
#define k_lunge_max_target_speed_squared 6.25f
#define k_lunge_lead_seconds 0.2f
#define k_lunge_acceleration_ticks 3.0f
#define k_lunge_braking_ticks 3.0f
#define k_lunge_ramp_ticks 6.0f
#define k_lunge_final_ticks 4.0f
#define k_lunge_gain_ticks 5.0f
#define k_lunge_facing_cosine 0.8660254f // of 30 degrees
#define k_lunge_forward_threshold 0.087155744f // cosine of 85 degrees
#define k_lunge_animation_distance 0.1f

#define k_ragdoll_settle_rate 0.8f
#define k_ragdoll_offset_fade_rate 6.6666665f
#define k_ragdoll_settle_seconds 0.2f
#define k_ragdoll_recent_hit_seconds 0.1f
#define k_ground_alignment_tolerance 0.0001f
#define k_platform_wake_speed_squared 0.0001f
#define k_animation_velocity_min_squared 9.99999905e-9f
#define k_platform_contact_seconds 0.15f
#define k_platform_up_cosine 0.5f // of 60 degrees
#define k_support_normal_minimum_z 0.70710677f // cosine of 45 degrees
#define k_surface_velocity_fraction 0.4f
#define k_ground_deceleration 2.0f
#define k_ground_upward_speed 0.01f
#define k_slow_speed_squared 2.25f
#define k_settled_speed_tolerance 0.05f
#define k_sphere_test_clearance 0.001f

// The lunge a biped is making. s_biped in bipeds.cpp shows the fields that the biped's own code sets.
struct s_biped_lunge_state
{
	long ticks_left; // Estimate until the end of the lunge. The melee action reads it to time the strike.
	long elapsed_ticks;
	long duration_ticks; // The planned length.
	bool fast; // Set by the caller for a higher top speed.
	bool active; // Set once the lunge has a plan.
	bool limited; // The limit cut the plan short. The endpoint then stays where it is.
	byte pad0f;
	point3f start;
	vector3f target_displacement; // Target motion allowed for in the initial plan.
	real target_forward_speed;
	real distance; // The planned length in world units.
	point3f target; // The endpoint.
	vector3f direction;
	real limit; // Initial distance limit, or zero for none.
	bool braking;
	byte pad4d[3];
	real braking_speed; // Braking speed in world units per tick, at least the residual speed.
	real braking_distance; // Initial braking gap, at least the minimum step.
	vector3f initial_aim; // The biped's code saves its aim here when the lunge begins.
};
CHECK_OFFSET(s_biped_lunge_state, fast, 0xc);
CHECK_OFFSET(s_biped_lunge_state, active, 0xd);
CHECK_OFFSET(s_biped_lunge_state, limit, 0x48);
CHECK_OFFSET(s_biped_lunge_state, initial_aim, 0x58);
CHECK_SIZE(s_biped_lunge_state, 0x64);

// Clears the lunge of a biped that enters lunge mode: the target, timing, braking, distance limit and fast setting.
// @retail 0x1eb640
void biped_lunge_reset(s_biped_lunge_state *state)
{
	state->distance = 0.0f;
	state->elapsed_ticks = 0;
	state->duration_ticks = 0;
	state->ticks_left = 0;
	state->fast = false;
	state->active = false;
	state->limited = false;
	state->target_displacement = *g_real_math_zero_vector3d;
	state->target_forward_speed = 0.0f;
	state->target = *g_real_math_origin3d;
	state->direction = *g_real_math_zero_vector3d;
	state->braking = false;
	state->braking_speed = 0.0f;
	state->braking_distance = 0.0f;
	state->start = *g_real_math_origin3d;
	state->limit = 0.0f;
	state->initial_aim = *g_real_math_forward3d;
}

/* Rotates the vector about a unit axis using the sine and cosine of the angle. */
PRIVATE __forceinline void rotate_direction(vector3f *vector, const vector3f *axis, real sine, real cosine)
{
	real dot = dot3f(vector, axis);
	real projected = dot * (1.0f - cosine);
	real cross_i = vector->j * axis->k - vector->k * axis->j;
	real cross_j = vector->k * axis->i - vector->i * axis->k;
	real cross_k = vector->i * axis->j - vector->j * axis->i;
	vector->i = vector->i * cosine + projected * axis->i - cross_i * sine;
	vector->j = vector->j * cosine + projected * axis->j - cross_j * sine;
	vector->k = vector->k * cosine + projected * axis->k - cross_k * sine;
}

// Rotates both axes to align up with the support normal. The outputs stay unchanged if the
// directions nearly agree or their cross product is too short to give a rotation axis.
// The keep-axes flag is set if the rotation of the physics body is not locked. It copies the input axes instead.
// @retail 0x1ecf50
void biped_ragdoll_align_to_ground(vector3f *forward, vector3f *up, s_biped_movement_input *input)
{
	if (!(input->flags & k_movement_keep_axes))
	{
		real dot = dot3f(&input->up, &input->support_direction);
		dot = PIN(dot, -1.0f, 1.0f);
		if (!(fabs(dot - 1.0f) < k_ground_alignment_tolerance))
		{
			real cosine = PIN(dot, -1.0f, 1.0f);
			real angle = (real)acos(cosine);
			if (angle != 0.0f)
			{
				vector3f axis;
				cross3f(&input->up, &input->support_direction, &axis);
				if (vector3f_normalize_get_length(&axis) != 0.0f)
				{
					*up = input->up;
					*forward = input->forward;
					rotate_direction(up, &axis, (real)sin(angle), (real)cos(angle));
					rotate_direction(forward, &axis, (real)sin(angle), (real)cos(angle));
					vector3f_normalize_get_length(up);
					vector3f_normalize_get_length(forward);
				}
			}
		}
	}
	else
	{
		*forward = input->forward;
		*up = input->up;
	}
}

void biped_lunge_step(s_biped_lunge_state *state, bool has_target, vector3f *target_velocity, point3f *target_position,
	s_biped_physics_move *output, real target_distance, vector3f *facing, vector3f *velocity, point3f *position);

// Computes one tick of lunge velocity and signals when to end the lunge.
// Subtracts the platform's velocity from both bodies before limiting the target's speed
// and adds it back to the biped's result. Even an inactive platform supplies the linear velocity
// stored for it in g_object_carrier_list. The target's speed relative to the platform is capped at
// 2.5 world units per second.
// @retail 0x1eb6f0
inline void biped_lunge_update_velocity(s_biped_movement_input *input, s_biped_lunge_state *state, s_biped_physics_move *output)
{
	/* The address of the parameter is taken to match the original's code. */
	s_biped_lunge_state *const *state_reference = &state;
	vector3f target_velocity = input->lunge_target_velocity;
	vector3f biped_velocity = input->body_velocity;
	vector3f platform_velocity;
	bool has_platform_velocity = platform_get_velocity(input->carrier_object_index, &platform_velocity);
	if (has_platform_velocity == true)
	{
		biped_velocity.i -= platform_velocity.i;
		biped_velocity.j -= platform_velocity.j;
		biped_velocity.k -= platform_velocity.k;
		target_velocity.i -= platform_velocity.i;
		target_velocity.j -= platform_velocity.j;
		target_velocity.k -= platform_velocity.k;
	}
	real target_speed_squared = target_velocity.k * target_velocity.k + target_velocity.j * target_velocity.j +
		target_velocity.i * target_velocity.i;
	if (target_speed_squared > k_lunge_max_target_speed_squared)
	{
		double scale = k_lunge_max_target_speed / sqrt(target_speed_squared);
		target_velocity.i = (real)(target_velocity.i * scale);
		target_velocity.j = (real)(target_velocity.j * scale);
		target_velocity.k = (real)(target_velocity.k * scale);
	}
	biped_lunge_step(*state_reference, input->has_lunge_target, &target_velocity, &input->lunge_target,
		output, input->lunge_distance, &input->facing, &biped_velocity, &input->position);
	if (has_platform_velocity)
	{
		s_biped_physics_move *result = output;
		result->velocity.i += platform_velocity.i;
		result->velocity.j += platform_velocity.j;
		result->velocity.k += platform_velocity.k;
	}
}

// Returns the squared distance to the lunge target, including the height difference.
static inline real distance_squared(point3f const *start, point3f const *end)
{
	real dx = start->x - end->x;
	real dy = start->y - end->y;
	real dz = start->z - end->z;
	return dz * dz + dy * dy + dx * dx;
}

// Advances the lunge one tick, choosing the velocity and signaling when to stop.
// An active lunge keeps its endpoint and direction if it loses the target.
// target_distance is the horizontal gap between the two bodies when the caller can measure it.
// Without a usable initial target, the caller aims 0.3 world units straight ahead and limits the lunge to that
// distance.
// The first plan takes its direction from target_position and its length from target_distance.
// @retail 0x1eb8a0
void biped_lunge_step(
	s_biped_lunge_state *state,
	bool has_target,
	vector3f *target_velocity,
	point3f *target_position,
	s_biped_physics_move *output,
	real target_distance,
	vector3f *facing,
	vector3f *velocity,
	point3f *position)
{
	bool finished = false;

	if (has_target)
	{
		if (!state->active && target_distance > k_lunge_minimum_step)
		{
			// Estimate travel time before allowing for target motion.
			real distance = state->limit != 0.0f ? MIN(target_distance, state->limit) : target_distance;
			real speed = state->fast ? k_fast_lunge_speed : k_lunge_speed;
			real step = PIN(distance * k_lunge_step_fraction, k_lunge_minimum_step, g_game_time_globals->seconds_per_tick * speed);
			real acceleration_distance = 0.5f * (step * k_lunge_acceleration_distance_factor);
			real step_third = step * (1.0f / k_lunge_acceleration_ticks);
			real braking_distance = 0.5f * ((step - step_third) * k_lunge_braking_ticks);
			real estimated_ticks = k_lunge_ramp_ticks;
			real cruise_distance = MAX(0.0f, distance - acceleration_distance - braking_distance);
			if (step > k_lunge_minimum_step)
			{
				real cruise_ticks = cruise_distance / step;

				estimated_ticks = cruise_ticks + k_lunge_ramp_ticks;
			}

			// The forward component determines how much to lead. The full target velocity
			// supplies the displacement, including sideways motion.
			state->target_forward_speed = dot3f(target_velocity, facing);
			vector3f delta;
			vector3d_from_points3d(position, target_position, &delta);
			real lead_fraction = PIN(state->target_forward_speed * k_lunge_lead_speed_scale, 0.0f,
				k_lunge_max_target_speed) * k_lunge_lead_fraction_per_speed;
			real length = magnitude3d(&delta);
			if (length > k_lunge_minimum_step)
				vector3f_scale(&delta, target_distance / length, &delta);
			vector3f_scale(target_velocity,
				(g_game_time_globals->seconds_per_tick * estimated_ticks) * lead_fraction, &state->target_displacement);
			vector3f_add(&delta, &state->target_displacement, &delta);

			// Recompute travel time with the lead and cap the endpoint at the lunge limit.
			real led_distance = magnitude3d(&delta);
			real planned_distance = state->limit != 0.0f ? MIN(led_distance, state->limit) : led_distance;
			speed = state->fast ? k_fast_lunge_speed : k_lunge_speed;
			step = PIN(planned_distance * k_lunge_step_fraction, k_lunge_minimum_step, g_game_time_globals->seconds_per_tick * speed);
			acceleration_distance = 0.5f * (step * k_lunge_acceleration_distance_factor);
			real planned_braking_distance = 0.5f * ((step - step * (1.0f / k_lunge_braking_ticks)) * k_lunge_braking_ticks);
			real planned_ticks = k_lunge_ramp_ticks;
			real planned_cruise_distance = MAX(0.0f, planned_distance - acceleration_distance - planned_braking_distance);
			if (step > k_lunge_minimum_step)
				planned_ticks = planned_cruise_distance / step + k_lunge_ramp_ticks;

			state->limited = state->limit != 0.0f && led_distance > state->limit;
			state->start = *position;
			state->distance = state->limited ? state->limit : led_distance;
			state->active = true;
			state->duration_ticks = (long)(planned_ticks + (state->fast ? k_fast_lunge_extra_ticks : k_lunge_extra_ticks));
			if (led_distance > k_lunge_minimum_step)
				point_offset_along_vector(position, &delta, state->distance / led_distance, &state->target);
			else
				state->target = *position;
			vector3d_from_points3d(position, &state->target, &state->direction);
			if (vector3f_normalize_get_length(&state->direction) == 0.0f)
				state->direction = *facing;
		}

		// Keep the original endpoint if the limit shortened the initial plan. Otherwise set it along
		// the current direction using the requested distance and a lead based on the initial forward speed.
		// The distance is the horizontal gap between the closest points on the biped and the target's root.
		// If the initial search finds no points, bipeds.cpp supplies a short step straight ahead.
		if (state->active)
		{
			if (!state->limited)
			{
				point_offset_along_vector(position, &state->direction, target_distance, &state->target);
				point_offset_along_vector(&state->target, &state->direction,
					PIN(state->target_forward_speed, 0.0f, k_lunge_max_target_speed) * k_lunge_lead_seconds, &state->target);
			}
			vector3d_from_points3d(position, &state->target, &state->direction);
			if (vector3f_normalize_get_length(&state->direction) == 0.0f)
				state->direction = *facing;
		}
		/* Use the biped's facing for the lunge direction if the two differ by over 30 degrees. */
		if (dot3f(&state->direction, facing) < k_lunge_facing_cosine)
			state->direction = *facing;
	}

	// Work in units per tick. On the first tick the displacement starts at zero,
	// but the incoming forward speed still limits acceleration and affects braking.
	output->velocity = *velocity;
	if (state->active)
	{
		real distance = state->distance;
		real speed = state->fast ? k_fast_lunge_speed : k_lunge_speed;
		real step = PIN(distance * k_lunge_step_fraction, k_lunge_minimum_step, g_game_time_globals->seconds_per_tick * speed);
		real step_gain = step * (1.0f / k_lunge_acceleration_ticks);
		real step_loss = step * (1.0f / k_lunge_braking_ticks);
		real elapsed_ticks = (real)state->elapsed_ticks;
		real forward_step = dot3f(velocity, &state->direction) * g_game_time_globals->seconds_per_tick;
		real planned_stop_distance = 0.5f * ((step - step_loss) * k_lunge_braking_ticks);
		vector3f displacement = state->elapsed_ticks == 0 ? *g_real_math_zero_vector3d : *velocity;
		real stopping_distance = 0.5f * ((forward_step - step_loss) * k_lunge_braking_ticks);
		stopping_distance = MAX(0.0f, stopping_distance);
		vector3f_scale(&displacement, g_game_time_globals->seconds_per_tick, &displacement);
		real remaining = (real)sqrt(distance_squared(&state->target, position));

		if (step <= k_lunge_minimum_step)
		{
			state->braking = true;
			finished = true;
			state->ticks_left = 0;
		}
		// Accelerate for up to five ticks, then coast until braking must begin.
		else if (!(state->braking || stopping_distance > remaining ||
			(real)(state->duration_ticks - state->elapsed_ticks) <= k_lunge_final_ticks))
		{
			if (elapsed_ticks < k_lunge_gain_ticks)
			{
				vector3f_add_scaled(&displacement, &state->direction,
					MIN(step_gain, MAX(0.0f, step - MAX(0.0f, forward_step))), &output->velocity);
				vector3f_scale(&output->velocity, (real)g_game_time_globals->ticks_per_second, &output->velocity);
				state->ticks_left = (long)(0.5f + ((remaining -
					(((k_lunge_acceleration_ticks - elapsed_ticks) - 0.5f) * step * 0.5f + planned_stop_distance)) / step +
					(k_lunge_acceleration_ticks - elapsed_ticks) + k_lunge_braking_ticks));
			}
			else
			{
				output->velocity = displacement;
				vector3f_scale(&output->velocity, (real)g_game_time_globals->ticks_per_second, &output->velocity);
				state->ticks_left = (long)(((remaining - planned_stop_distance) / step + k_lunge_braking_ticks) - 0.5f);
			}
		}
		else
		{
			// Braking records the initial gap, but only the saved speed enters each braking step.
			real residual_step = PIN(state->target_forward_speed * k_lunge_residual_speed_scale,
				k_lunge_min_residual_speed, k_lunge_max_residual_speed) * g_game_time_globals->seconds_per_tick;
			vector3f heading = displacement;
			real step_length = magnitude3d(&displacement);
			real heading_length = vector3f_normalize_get_length(&heading);
			if (!state->braking)
			{
				state->braking = true;
				state->braking_speed = MAX(residual_step, step_length - residual_step);
				state->braking_distance = MAX(k_lunge_minimum_step, remaining);
			}
			// Forward braking removes up to a quarter of the initial braking speed each tick.
			// The threshold is the cosine of 85 degrees times the step length in world units.
			// With steps this short, almost every heading on the facing side counts as forward.
			if (dot3f(facing, &heading) > step_length * k_lunge_forward_threshold && heading_length != 0.0f)
			{
				real braking_step = state->braking_speed * k_lunge_braking_fraction;
				if (step_length > k_lunge_minimum_step)
				{
					vector3f_add_scaled(&displacement, &heading, 0.0f - MIN(braking_step, step_length), &output->velocity);
					vector3f_scale(&output->velocity, (real)g_game_time_globals->ticks_per_second, &output->velocity);
					state->ticks_left = (long)(remaining / planned_stop_distance - 0.5f);
				}
				else
				{
					finished = true;
					state->ticks_left = 0;
				}
			}
			else
			{
				// A body that moves sideways or backward, or hardly moves, brakes here.
				// As in the original, leave velocity in units per tick and clear ticks_left only at lunge end.
				real brake = (state->braking_speed + residual_step) * (1.0f / k_lunge_braking_ticks);
				vector3f_add_scaled(&displacement, &heading, 0.0f - MIN(brake, step_length), &output->velocity);
				if (step_length - brake + k_lunge_minimum_step < residual_step)
				{
					finished = true;
					state->ticks_left = 0;
				}
			}
		}
	}

	// ticks_left also tells the melee action when to start the strike. Request the end of
	// lunge physics when the estimate expires, braking finishes or the grace period runs out.
	state->elapsed_ticks++;
	if (!finished && state->ticks_left > 0 && state->elapsed_ticks < state->duration_ticks + k_lunge_timeout_grace_ticks)
		output->flags &= ~k_move_end_mode;
	else
		output->flags |= k_move_end_mode;
}

// Sets the animation direction to forward for a lunge request of at least 0.1 world units with a target.
// @retail 0x1ec3f0
void biped_lunge_set_step_direction(s_biped_movement_input *input, s_biped_physics_move *output)
{
	if (input->has_lunge_target && input->lunge_distance >= k_lunge_animation_distance)
		output->direction = _movement_direction_forward;
}

// Clears the state of a biped that enters fallen-body mode, even if it was in that mode already: the contact
// history, the platform attachment and the saved hit. The ground normal starts as straight up.
// @retail 0x1ec570
void biped_ragdoll_reset(s_biped_ragdoll_state *state)
{
	state->ground_normal = *g_real_math_up3d;
	state->contact_ticks = 0;
	state->grounded_ticks = 0;
	state->slow_ticks = 0;
	state->fast_ticks = 0;
	state->settled_ticks = 0;
	state->is_on_static_ground = false;
	state->sphere_shape_index = 0;
	state->platform_object_index = NONE;
	state->platform_node_index = NONE;
	state->previous_carrier_velocity = *g_real_math_zero_vector3d;
	state->has_surface_velocity = false;
	state->hit_time = NONE;
	state->hit_node_index = NONE;
	state->hit_direction = *g_real_math_zero_vector3d;
	state->start_time = NONE;
}

// Returns the fraction of the 1.25-second settling time elapsed, or 1 if no ragdoll has started.
// biped_ragdoll_scale_joints uses the remaining fraction to widen the joint limits.
// @retail 0x1ec5f0
real biped_ragdoll_get_settle_fraction(s_biped_ragdoll_state const *state)
{
	real result = 1.0f;
	if (state->start_time != NONE)
	{
		real elapsed = (g_game_time_globals->game_time - state->start_time) * g_game_time_globals->seconds_per_tick * k_ragdoll_settle_rate;
		result = PIN(elapsed, 0.0f, 1.0f);
	}
	return result;
}

// Returns the weight of the offset that places the animation nodes below the physics bodies as the ragdoll
// starts. It falls from 1 to 0 over 0.15 seconds. biped_ragdoll_get_node_offset multiplies it by -0.125.
// Returns 0 if no ragdoll has started.
// @retail 0x1ec640
real biped_ragdoll_node_offset_weight(s_biped_ragdoll_state const *state)
{
	real result = 0.0f;
	if (state->start_time != NONE)
	{
		result = (g_game_time_globals->game_time - state->start_time) * g_game_time_globals->seconds_per_tick * k_ragdoll_offset_fade_rate;
		result = PIN(1.0f - result, 0.0f, 1.0f);
	}
	return result;
}

// Returns true if the fallen biped can start its ragdoll on static ground with no surface velocity.
// Both the grounded and slow counters must be nonzero, or the settling counter must exceed 0.2 seconds.
// Excess speed pauses the settling counter.
// @retail 0x1ecef0
bool biped_ragdoll_can_start(s_biped_ragdoll_state const *state)
{
	return state->is_on_static_ground && !state->has_surface_velocity &&
		((state->grounded_ticks && state->slow_ticks) ||
		state->settled_ticks > real_to_long(g_game_time_globals->ticks_per_second * k_ragdoll_settle_seconds));
}

// Tells whether the fatal hit was recent enough to push the body. If so, gives the node it struck and its direction.
// @retail 0x1ed430
bool biped_ragdoll_has_recent_hit(s_biped_ragdoll_state const *state, vector3f *direction, long *node_index)
{
	bool result = false;
	if (state->hit_time != NONE)
	{
		long current_time = g_game_time_globals->game_time;
		long limit = real_to_long(g_game_time_globals->ticks_per_second * k_ragdoll_recent_hit_seconds);
		if (current_time - state->hit_time <= limit)
		{
			*node_index = state->hit_node_index;
			*direction = state->hit_direction;
			result = true;
		}
	}
	return result;
}

// Releases a fallen biped from its platform. If its body is outside the physics world, it
// returns with the velocity, at the biped's position, of the platform that carries it this tick
// or carried it in the last, when available.
// @retail 0x1ed340
void __stdcall biped_ragdoll_detach_platform(s_biped_ragdoll_state *state, long object_index)
{
	/* The address of the parameter is taken to match the original's code. */
	long const *input_reference = &object_index;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	state->platform_object_index = NONE;
	state->platform_node_index = NONE;
	if (!TEST_FIELD_BIT(object->physics_active))
	{
		// The component lookups here and in the updates below stay written out to match the original's code.
		s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data +
			(object->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
		vector3f velocity;
		if (object_get_platform_velocity(*input_reference, &velocity, false))
		{
			object_store_velocities(object_index, &velocity, NULL, false);
			physlib_object_set_velocity(object_index, &velocity, NULL, true);
			if (velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i > k_platform_wake_speed_squared)
			{
				object_set_physics_at_rest(object_index, false);
				object_wake_with_parents(object_index);
				object_request_late_update(object_index);
			}
		}
		object_physics_add_to_world(object_index);
		physlib_component_rigid_bodies_activate(component);
	}
}

// Returns the tick count plus one, up to a maximum of 254.
PRIVATE __forceinline long movement_counter_increment(byte ticks)
{
	long next = ticks + 1;
	if (next > k_max_support_ticks)
		next = k_max_support_ticks;
	return next;
}

// Returns true if a unit direction is less than 60 degrees from straight up.
// A new contact needs a normal less than 45 degrees from straight up.
PRIVATE inline bool direction_faces_up(vector3f const *direction)
{
	vector3f const *up = g_real_math_up3d;
	return dot3f(up, direction) > k_platform_up_cosine;
}

// Tracks support for a fallen biped and updates the airborne flag in s_biped_physics_result.
// An attached biped leaves physics and follows a node, a moving part of the platform.
// The ride ends if the platform disappears or the biped's physics resumes.
// It also ends if the up axis tilts at least 60 degrees from vertical or the forward axis
// projected onto the support plane is too short to normalize.
// Each use casts input to s_biped_physics_input because a typed local changes the code the original compiler generates.
// @retail 0x1ed4a0
void biped_ragdoll_update_support(s_biped_ragdoll_state *state, dword *output, byte const *input)
{
	s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data +
		(((s_biped_physics_input const *)input)->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
	bool has_surface_velocity = component->rigid_bodies.data->surface_velocity_mode != 0;
	long support_contact_index = NONE;
	state->is_on_static_ground = false;
	// Drop a vanished platform before trying to follow its node.
	if (state->platform_object_index != NONE && !object_try_get(state->platform_object_index, (dword)NONE))
		biped_ragdoll_detach_platform(state, ((s_physlib_component *)(g_physlib_components->data +
			(((s_biped_physics_input const *)input)->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component)))->object_index);
	if (state->platform_object_index != NONE)
	{
		component = (s_physlib_component *)(g_physlib_components->data +
			(((s_biped_physics_input const *)input)->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
		long object_index = component->object_index;
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		if (!TEST_FIELD_BIT(object->physics_active))
		{
			s_object_common_datum *platform = OBJECT_DATUM_AT(state->platform_object_index);
			transform4x3f matrix;
			// The platform stores its node matrices at a byte offset from the start of the object.
			matrix4x3_concatenate((transform4x3f *)((byte *)platform + platform->node_matrices_offset +
				(short)state->platform_node_index * (long)sizeof(transform4x3f)),
				&state->platform_local_transform, &matrix);
			state->grounded_ticks = direction_faces_up(&matrix.up) ? movement_counter_increment(state->grounded_ticks) : 0;
			// Project forward onto the support plane. A projection shorter than 0.0001 ends the ride.
			if (state->grounded_ticks)
			{
				real projection = dot3f(&matrix.forward, &matrix.up);
				vector3f forward_along_up;
				vector3f_scale(&matrix.up, projection, &forward_along_up);
				vector3d_from_points3d(&forward_along_up.xyz, &matrix.forward.xyz, &matrix.forward);
				if (vector3f_normalize_get_length(&matrix.up) == 0.0f)
					matrix.up = *g_real_math_up3d;
				if (vector3f_normalize_get_length(&matrix.forward) != 0.0f)
				{
					object_set_position_and_axes(object_index, &matrix.position, &matrix.forward, &matrix.up, NULL, false);
					state->ground_normal = matrix.up;
				}
				else
					biped_ragdoll_detach_platform(state, object_index);
			}
			else
				biped_ragdoll_detach_platform(state, object_index);
		}
		else
			biped_ragdoll_detach_platform(state, object_index);
	}
	if (state->platform_object_index == NONE)
	{
		dword contact_flags = ((s_biped_physics_input const *)input)->flags;
		if (!(contact_flags & k_contact_skip_support))
		{
			component = (s_physlib_component *)(g_physlib_components->data +
				(((s_biped_physics_input const *)input)->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
			long contact_count = component->contacts.size;
			/* Choose the most upright contact normal less than 45 degrees from vertical. */
			real best_normal_z = -FLT_MAX;
			for (long i = 0; i < contact_count; i++)
			{
				if (component->contacts.data[i].normal.k > k_support_normal_minimum_z &&
					component->contacts.data[i].normal.k > best_normal_z)
				{
					support_contact_index = i;
					best_normal_z = component->contacts.data[i].normal.k;
				}
			}
			bool found_support;
			s_physlib_component_contact *contact;
			// Blend normals unless biped_is_airborne returns true. The platform pose discards the blend.
			if (support_contact_index != NONE)
			{
				contact = &component->contacts.data[support_contact_index];
				if (contact_flags & k_contact_was_airborne)
					state->ground_normal = contact->normal;
				else
				{
					state->ground_normal.i += contact->normal.i;
					state->ground_normal.j += contact->normal.j;
					state->ground_normal.k += contact->normal.k;
				}
				vector3f_normalize_or_default(&state->ground_normal, g_real_math_up3d);
				found_support = true;
				state->is_on_static_ground = contact->component_b == NONE;
			}
			else
			{
				state->ground_normal = *g_real_math_up3d;
				found_support = false;
			}
			if (physlib_component_any_rigid_body_active(component) && !found_support)
				goto clear_counters;
			// At rest, advance both counts without attaching, even if inactive and unsupported.
			if (((s_biped_physics_input const *)input)->flags & k_contact_at_rest)
			{
				state->grounded_ticks = movement_counter_increment(state->grounded_ticks);
				goto increment_duration;
			}
			state->grounded_ticks = direction_faces_up(&state->ground_normal)
				? movement_counter_increment(state->grounded_ticks) : 0;

			// Contact time can span objects and inactive ticks without support. Only the current contact must be on the
			// platform's main body.
			if (!state->grounded_ticks ||
				state->contact_ticks < real_to_long(g_game_time_globals->ticks_per_second * k_platform_contact_seconds))
				goto increment_duration;
			long platform_index = ((s_biped_physics_input const *)input)->platform_object_index;
			if (platform_index == NONE || support_contact_index == NONE)
				goto increment_duration;
			component = (s_physlib_component *)(g_physlib_components->data +
				(((s_biped_physics_input const *)input)->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
			contact = &component->contacts.data[support_contact_index];
			if (contact->object_index_b != platform_index)
				goto increment_duration;
			long object_index = component->object_index;
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			if (object->parent_index != NONE)
				goto increment_duration;
			s_object_common_datum *platform = OBJECT_DATUM_AT(platform_index);
			// Both platform tests use one load of the definition flags. Bit 6 is carries_objects.
			word definition_flags = ((s_object_definition *)g_tag_instances[platform->definition_index & k_tag_index_mask].bytes)->flags;
			if (!(bool)((definition_flags >> _object_carries_objects_bit) & 1) ||
				(bool)((definition_flags >> _object_prevents_platform_attachment_bit) & 1))
				goto increment_duration;
			long platform_component_index = platform->physlib_component_index;
			if (platform_component_index == NONE)
				goto increment_duration;
			s_physlib_component *platform_component = (s_physlib_component *)(g_physlib_components->data +
				(platform_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
			long node_index = platform_component->signed_main_body_node_index;
			if (node_index == NONE ||
				physlib_component_main_body_index(platform_component) != contact->signed_rigid_body_index_b)
				goto increment_duration;
			// Store the fallen pose relative to the main body's node so the platform can move the biped.
			// Subtracting the whole up vector leaves forward tilted. The ride above projects it onto the
			// support plane each tick, which gives the right heading.
			transform4x3f const *node_matrix = object_node_transform(platform_index, (short)node_index);
			state->ground_normal = contact->normal;
			vector3f_normalize_or_default(&state->ground_normal, g_real_math_up3d);
			transform4x3f matrix;
			object_compute_world_transform(object_index, &matrix);
			matrix.up = state->ground_normal;
			matrix.forward.i -= matrix.up.i;
			matrix.forward.j -= matrix.up.j;
			matrix.forward.k -= matrix.up.k;
			if (vector3f_normalize_get_length(&matrix.forward) != 0.0f)
			{
				matrix.left.i = matrix.forward.k * matrix.up.j - matrix.up.k * matrix.forward.j;
				matrix.left.j = matrix.up.k * matrix.forward.i - matrix.forward.k * matrix.up.i;
				matrix.left.k = matrix.forward.j * matrix.up.i - matrix.up.j * matrix.forward.i;
				transform4x3f inverse;
				matrix4x3_invert(node_matrix, &inverse);
				matrix4x3_concatenate(&inverse, &matrix, &state->platform_local_transform);
				state->platform_object_index = ((s_biped_physics_input const *)input)->platform_object_index;
				state->platform_node_index = node_index;
				/* The platform node now moves the biped in place of its physics body. */
				object_physics_remove_from_world(object_index);
			}
increment_duration:
			state->contact_ticks = movement_counter_increment(state->contact_ticks);
			goto counters_done;
		}
clear_counters:
		state->grounded_ticks = 0;
		state->contact_ticks = 0;
	}
counters_done:
	state->has_surface_velocity = has_surface_velocity;
	// Over 0.2 seconds of accumulated settling suppresses the airborne flag even off the ground.
	if (!state->grounded_ticks &&
		state->settled_ticks <= real_to_long(g_game_time_globals->ticks_per_second * k_ragdoll_settle_seconds))
		((s_biped_physics_result *)output)->flags |= k_contact_airborne;
	else
		((s_biped_physics_result *)output)->flags &= ~k_contact_airborne;
}

/* Returns the index of the last sphere after the current one that has room where the biped lies.
   Returns NONE if no later sphere fits.
   The console assumes three spheres. The port stops at the end of the list if it is shorter.
   Each sphere is tested at its own offset, allowing for the contact margin.
   A blocked sphere does not stop the search.
   Kept separate from biped_ragdoll_update_motion to match the original's code. */
static __forceinline long biped_ragdoll_find_clear_sphere(byte const *input, s_biped_ragdoll_state *state)
{
	s_biped_movement_input const *movement = (s_biped_movement_input const *)input;
	real clearance = g_physlib_contact_margin + k_sphere_test_clearance;
	long last_clear_index = NONE;
	s_physlib_pose transform;
	transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
	transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
	transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();
	for (long index = state->sphere_shape_index + 1; index < k_fallen_sphere_count; index++)
	{
		// The console reads on past the last one, and the body can take what stands there for its shape.
		PORT_BREAK_IF(index >= movement->definition->dead_sphere_shapes.count);
		// Each entry in the untyped array pairs a sphere with its placement.
		s_physics_transformed_sphere const *shape =
			&((s_physics_transformed_sphere const *)movement->definition->dead_sphere_shapes.address)[index];
		real radius = MAX(g_physlib_contact_margin, shape->sphere.radius - clearance);
		c_physlib_sphere_shape sphere(radius);
		transform.m_translation.set(movement->position.x, movement->position.y, movement->position.z);
		transform.m_translation.m_quad = _mm_add_ps(transform.m_translation.m_quad,
			shape->placement.transform[k_physlib_transform_translation_column]);
		transform4x3f matrix;
		matrix.scale = 1.0f;
		matrix.forward.i = 1.0f;
		matrix.forward.j = transform.m_rotation.m_col0(1);
		matrix.forward.k = transform.m_rotation.m_col0(2);
		matrix.left.i = transform.m_rotation.m_col1(0);
		matrix.left.j = 1.0f;
		matrix.left.k = transform.m_rotation.m_col1(2);
		matrix.up.i = transform.m_rotation.m_col2(0);
		matrix.up.j = transform.m_rotation.m_col2(1);
		matrix.up.k = 1.0f;
		matrix.position.x = transform.m_translation(0);
		matrix.position.y = transform.m_translation(1);
		matrix.position.z = transform.m_translation(2);
		if (!physlib_shape_has_contact(&matrix, &sphere, movement->component_index, movement->collision_layer))
			last_clear_index = index;
	}
	return last_clear_index;
}

/* Converts the supplied body index from short to long and returns true if it stores the result in slot.
   Returns false for NONE and leaves slot unchanged. The caller supplies the index of the main body,
   which represents the whole object. */
static inline bool movement_body_slot(short index, long *slot)
{
	if (index == NONE)
		return false;
	*slot = index;
	return true;
}

/* Returns true if it writes the main body's velocity at the given point. Returns false if there is no
   main body and leaves velocity unchanged. */
static inline bool movement_point_sample(s_physlib_component *component,
	point3f const *point, vector3f *velocity)
{
	long index;
	if (!movement_body_slot(physlib_component_main_rigid_body_index_get(component), &index))
		return false;
	physlib_component_rigid_body_point_velocity_get(velocity, index, component, point);
	return true;
}

// Computes the fallen biped's velocity from s_biped_movement_input and writes it to s_biped_physics_move.
// Sets aside 40 percent of the conveyor velocity before ground friction and animation steering.
// Tracks speed and settling before adding the change in the carrier's velocity and giving back the
// conveyor's share. A conveyor is a surface that moves what lies on it.
// Keeps the first collision sphere when required. Otherwise, if expansion is allowed, switches to the
// last later sphere that fits and rebuilds the physics component.
// Each use casts input because a typed local changes the code the original compiler generates.
// @retail 0x1ec690
inline void biped_ragdoll_update_motion(byte const *input, s_biped_ragdoll_state *state, byte *output)
{
	bool has_carrier_velocity_change = false;
	s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data +
		(((s_biped_movement_input const *)input)->component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
	bool has_surface_velocity = component->rigid_bodies.data->surface_velocity_mode != 0;
	((s_biped_physics_move *)output)->velocity = ((s_biped_movement_input const *)input)->body_velocity;
	vector3f carrier_velocity_change;
	vector3f surface_share;
	// Set aside part of the conveyor velocity before applying ground friction.
	if (has_surface_velocity)
	{
		// Only the first three components of the physics vector carry velocity.
		vector3f const *source_velocity = (vector3f const *)&component->rigid_bodies.data->conveyor_motion;
		surface_share.i = source_velocity->i;
		surface_share.j = source_velocity->j;
		surface_share.k = source_velocity->k;
		surface_share.i *= k_surface_velocity_fraction;
		surface_share.j *= k_surface_velocity_fraction;
		surface_share.k *= k_surface_velocity_fraction;
		vector3d_from_points3d(&surface_share.xyz, &((s_biped_physics_move *)output)->velocity.xyz,
			&((s_biped_physics_move *)output)->velocity);
	}
	// An attached biped follows the platform's pose. Otherwise sample the carrier's velocity at the biped.
	if (state->platform_object_index != NONE)
	{
		if (!object_try_get(state->platform_object_index, (dword)NONE))
			biped_ragdoll_detach_platform(state, ((s_physlib_component *)(g_physlib_components->data +
				(((s_biped_movement_input const *)input)->component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component)))->object_index);
	}
	else if (((s_biped_movement_input const *)input)->carrier_object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(((s_biped_movement_input const *)input)->carrier_object_index);
		s_physlib_component *support_component = physlib_component_get(object->physlib_component_index);
		vector3f current_carrier_velocity;
		if (movement_point_sample(support_component,
			&((s_biped_movement_input const *)input)->position, &current_carrier_velocity))
		{
			vector3d_from_points3d(&state->previous_carrier_velocity.xyz,
				&current_carrier_velocity.xyz, &carrier_velocity_change);
			has_carrier_velocity_change = length_sq3f(&state->previous_carrier_velocity) > 0.0f;
			state->previous_carrier_velocity = current_carrier_velocity;
		}
	}
	else
		state->previous_carrier_velocity = *g_real_math_zero_vector3d;
	// On the ground, skip friction only when both the original and adjusted velocities are rising fast enough.
	if (state->grounded_ticks && (k_ground_upward_speed > ((s_biped_physics_move *)output)->velocity.k ||
		k_ground_upward_speed > ((s_biped_movement_input const *)input)->body_velocity.k))
	{
		real speed_y = ((s_biped_physics_move *)output)->velocity.j;
		real speed_x = ((s_biped_physics_move *)output)->velocity.i;
		real magnitude = (real)sqrt(speed_x * speed_x + speed_y * speed_y);
		real decrement = game_time_step() * k_ground_deceleration;
		if (magnitude > decrement)
		{
			real scale = 1.0f - decrement / magnitude;
			((s_biped_physics_move *)output)->velocity.i *= scale;
			((s_biped_physics_move *)output)->velocity.j *= scale;
		}
		else
		{
			((s_biped_physics_move *)output)->velocity.i = 0.0f;
			((s_biped_physics_move *)output)->velocity.j = 0.0f;
		}
	}
	// Rotate animation velocity into world space and limit the horizontal change from the original body velocity.
	vector3f const *target = &((s_biped_movement_input const *)input)->velocity;
	if (target->i * target->i + target->j * target->j + target->k * target->k > k_animation_velocity_min_squared)
	{
		/* This leaves bit 0 unchanged. Written this way to match the original's code. */
		if (((s_biped_physics_move *)output)->flags & k_move_slipping)
			((s_biped_physics_move *)output)->flags |= k_move_slipping;
		else
			((s_biped_physics_move *)output)->flags &= ~k_move_slipping;
		point2f desired;
		desired.x = ((s_biped_movement_input const *)input)->forward.i * ((s_biped_movement_input const *)input)->velocity.i -
			((s_biped_movement_input const *)input)->forward.j * ((s_biped_movement_input const *)input)->velocity.j;
		desired.y = ((s_biped_movement_input const *)input)->velocity.i * ((s_biped_movement_input const *)input)->forward.j +
			((s_biped_movement_input const *)input)->forward.i * ((s_biped_movement_input const *)input)->velocity.j;
		vector2f delta;
		vector2d_from_points2d(&((s_biped_movement_input const *)input)->body_velocity.xy, &desired, &delta.xy);
		real length = magnitude2d(&delta);
		real acceleration = (((s_biped_movement_input const *)input)->low_flags & k_movement_airborne) ?
			((s_biped_movement_input const *)input)->airborne_acceleration :
			((s_biped_movement_input const *)input)->acceleration;
		real maximum = game_time_step() * acceleration;
		if (length > maximum)
			planar_scale(&delta, maximum / length, &delta);
		((s_biped_physics_move *)output)->velocity.i += delta.i;
		((s_biped_physics_move *)output)->velocity.j += delta.j;
	}
	// Count consecutive ticks in each speed range. A body at rest always counts as slow.
	if (!(((s_biped_movement_input const *)input)->low_flags & k_movement_at_rest) &&
		!(k_slow_speed_squared > length_sq3f(&((s_biped_physics_move *)output)->velocity)))
	{
		state->slow_ticks = 0;
		state->fast_ticks = movement_counter_increment(state->fast_ticks);
	}
	else
	{
		state->slow_ticks = movement_counter_increment(state->slow_ticks);
		state->fast_ticks = 0;
	}
	/* Reset to the first sphere or switch to a later one if it has room. */
	if (((s_biped_movement_input const *)input)->keeps_small_shape)
		state->sphere_shape_index = 0;
	else if (((s_biped_movement_input const *)input)->can_expand_shape && state->sphere_shape_index < k_fallen_sphere_count - 1)
	{
		long selected = biped_ragdoll_find_clear_sphere(input, state);
		if (selected != NONE)
		{
			s_physlib_component *current = (s_physlib_component *)(g_physlib_components->data +
				(((s_biped_movement_input const *)input)->component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
			state->sphere_shape_index = (byte)selected;
			physlib_object_rebuild_component(current->object_index, 0);
		}
	}

	// Settling requires contact. A contact passes if the other body has no physics component
	// or its object index matches the carrier's. Even a side contact can pass.
	long contact_count = component->contacts.size;
	if (contact_count)
	{
		long rigid_body_index = physlib_component_main_rigid_body_index_get(component);
		bool all_component_contacts_match_carrier = true;
		for (long i = 0; i < contact_count; i++)
		{
			s_physlib_component_contact *contact = &component->contacts.data[i];
			if (contact->component_b != NONE && contact->object_index_b != ((s_biped_movement_input const *)input)->carrier_object_index)
			{
				all_component_contacts_match_carrier = false;
				break;
			}
		}
		// Lost or conflicting contact or a missing main body resets settling. Excess speed only pauses it.
		// PIN leaves a value inside its limits unchanged, so each comparison below is a range test.
		// Each horizontal velocity component may range from -0.05 to 0.05 world units per second.
		// Upward speed may reach 0.05. Downward speed may reach the value of gravity plus 0.05.
		if (all_component_contacts_match_carrier && rigid_body_index != NONE)
		{
			if (PIN(((s_biped_physics_move *)output)->velocity.i, -k_settled_speed_tolerance, k_settled_speed_tolerance) ==
				((s_biped_physics_move *)output)->velocity.i)
			{
				if (PIN(((s_biped_physics_move *)output)->velocity.j, -k_settled_speed_tolerance, k_settled_speed_tolerance) ==
					((s_biped_physics_move *)output)->velocity.j)
				{
					real minimum = 0.0f - g_physics_globals->gravity - k_settled_speed_tolerance;
					if (PIN(((s_biped_physics_move *)output)->velocity.k, minimum, k_settled_speed_tolerance) ==
						((s_biped_physics_move *)output)->velocity.k)
						state->settled_ticks = movement_counter_increment(state->settled_ticks);
				}
			}
		}
		else
			state->settled_ticks = 0;
	}
	else
		state->settled_ticks = 0;

	// Restore motion contributed by the support and the conveyor after the settling test.
	if (has_carrier_velocity_change)
		vector3f_add(&carrier_velocity_change, &((s_biped_physics_move *)output)->velocity, &((s_biped_physics_move *)output)->velocity);
	if (has_surface_velocity)
		vector3f_add(&((s_biped_physics_move *)output)->velocity, &surface_share, &((s_biped_physics_move *)output)->velocity);
}
