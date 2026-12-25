// @flags /O2 /Ob1 /arch:SSE /Gr
// A lunge follows a moving target. A fallen biped can ride a moving platform
// or settle on static ground and become a ragdoll. Kill volumes are checked separately.

#include "biped_lunge_and_ragdoll.h"
#include "havok_components.h"
#include "character_physics_records.h"
#include "object_tag_definitions.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "game_state_memory.h"
#include "kill_volumes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_normalize.h"
#include <math.h>
#include <string.h>

#include "render_light_setup.h"
#include "fullscreen_passes.h"
#include "moving_platform_velocity.h"
#include "trigger_volumes.h"
#include "object_transforms.h"
#include "game_havok_world.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "havok_component_main_body.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "polygon_clip_and_projection.h"
#include "impacts.h"
#include "object_default_placement.h"
#include "object_queries.h"
#include "physics_globals.h"
#include "vector_magnitudes.h"
#include "physics_part_tables.h"
#include "havok_multisphere_query.h"
#include <float.h>
#include <xmmintrin.h>

// The contact query and the movement step pack their flags differently.
enum
{
	k_contact_at_rest = 1,
	k_contact_was_airborne = 2,
	k_contact_skip_support = 0x40,
	k_contact_airborne = 1,
	k_movement_at_rest = 2,
	k_movement_airborne = 4,
	k_movement_keep_axes = 0x40,
	k_move_slipping = 1,
	k_move_end_mode = 4,
	_move_forward = 4
};

enum
{
	_physics_active_bit = 6,
	_object_carries_objects_bit = 6,
	_object_prevents_platform_attachment_bit = 11,
	k_max_support_ticks = 254,
	k_fallen_sphere_count = 3,
	k_lunge_timeout_grace_ticks = 6,
	k_fast_lunge_extra_ticks = 7,
	k_lunge_extra_ticks = 1,
	k_kill_volume_word_shift = 5,
	k_kill_volume_bit_mask = 31,
	k_no_trigger_volume = 0xffff
};

#define k_lunge_lead_speed_scale 1.5f
#define k_lunge_lead_fraction_per_speed 0.4f
#define k_lunge_residual_speed_scale 1.5
#define k_lunge_min_residual_speed 0.75
#define k_lunge_max_residual_speed 3.5
#define k_lunge_braking_fraction 0.25f
#define k_lunge_speed 8.0f
#define k_fast_lunge_speed 12.0f
#define k_lunge_step_fraction 0.375f
#define k_lunge_acceleration_span 4.0f
#define k_lunge_minimum_step 0.001f
#define k_lunge_max_target_speed 2.5f
#define k_lunge_max_target_speed_squared 6.25f
#define k_lunge_lead_seconds 0.2f
#define k_lunge_acceleration_ticks 3.0f
#define k_lunge_braking_ticks 3.0f
#define k_lunge_ramp_ticks 6.0f
#define k_lunge_final_ticks 4.0f
#define k_lunge_gain_ticks 5.0f
#define k_lunge_facing_cosine 0.8660254f
#define k_lunge_forward_threshold 0.087155744f
#define k_lunge_animation_distance 0.1f

#define k_ragdoll_settle_rate 0.8f
#define k_ragdoll_offset_fade_rate 6.6666665f
#define k_ragdoll_settle_seconds 0.2f
#define k_ragdoll_recent_hit_seconds 0.1f
#define k_ground_alignment_tolerance 0.0001f
#define k_platform_wake_speed_squared 0.0001f
#define k_animation_velocity_min_squared 9.99999905e-9f
#define k_platform_contact_seconds 0.15f
#define k_platform_up_cosine 0.5f
#define k_support_normal_minimum_z 0.70710677f
#define k_surface_velocity_fraction 0.4f
#define k_ground_deceleration 2.0f
#define k_ground_upward_speed 0.01f
#define k_slow_speed_squared 2.25f
#define k_settled_speed_tolerance 0.05f
#define k_sphere_test_clearance 0.001f

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Travel and braking are measured in units per tick. A zero distance limit allows
// the endpoint to move as the gap to the target changes.
struct s_ease_state
{
	long ticks_left;
	long elapsed_ticks;
	long duration_ticks;
	bool fast;
	bool active;
	bool limited;
	byte pad0f;
	point3f start;
	vector3f target_displacement;
	real target_forward_speed;
	real distance;
	point3f target;
	vector3f direction;
	real limit;
	bool braking;
	byte pad4d[3];
	real braking_speed;
	real braking_distance;
	vector3f initial_aim;
};
CHECK_OFFSET(s_ease_state, fast, 0xc);
CHECK_OFFSET(s_ease_state, active, 0xd);
CHECK_OFFSET(s_ease_state, limit, 0x48);
CHECK_OFFSET(s_ease_state, initial_aim, 0x58);
CHECK_SIZE(s_ease_state, 0x64);

// Called when a biped enters the lunge mode.
// @retail 0x1eb640
void biped_lunge_reset(s_ease_state *state)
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

// The lunge callback writes only the flags and velocity in s_biped_physics_move.
struct s_ease_output
{
	dword flags;
	long direction;
	byte force_animation;
	byte unknown09[3];
	vector3f velocity;
};
CHECK_OFFSET(s_ease_output, direction, 0x4);
CHECK_OFFSET(s_ease_output, force_animation, 0x8);
CHECK_OFFSET(s_ease_output, velocity, 0xc);

// character_physics_set_ragdoll_input supplies the ground normal or world up.
struct s_direction_rotation_input
{
	byte unknown00[0x14];
	dword flags;
	byte unknown18[0xac - 0x18];
	vector3f support_direction;
	byte unknownb8[0xf4 - 0xb8];
	vector3f forward;
	vector3f up;
};
CHECK_OFFSET(s_direction_rotation_input, support_direction, 0xac);
CHECK_OFFSET(s_direction_rotation_input, forward, 0xf4);
CHECK_OFFSET(s_direction_rotation_input, up, 0x100);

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

// Rotates both axes to align up with the support normal. Nearly aligned or exactly opposite vectors
// leave the outputs unchanged. The keep-axes flag bypasses alignment and copies the input axes.
// @retail 0x1ecf50
void biped_ragdoll_align_to_ground(vector3f *forward, vector3f *up, s_direction_rotation_input *input)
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

// character_physics_set_lunge_target fills the target fields in the movement input.
struct s_ease_input
{
	byte unknown00[0xc];
	long support_object_index;
	byte unknown10[0xbc - 0x10];
	bool has_lunge_target;
	byte unknownbd[3];
	point3f target_position;
	vector3f target_velocity;
	real target_distance;
	byte unknowndc[0xe8 - 0xdc];
	point3f position;
	byte unknownf4[0x118 - 0xf4];
	vector3f facing;
	vector3f ground_velocity;
};
CHECK_OFFSET(s_ease_input, support_object_index, 0xc);
CHECK_OFFSET(s_ease_input, has_lunge_target, 0xbc);
CHECK_OFFSET(s_ease_input, target_position, 0xc0);
CHECK_OFFSET(s_ease_input, target_velocity, 0xcc);
CHECK_OFFSET(s_ease_input, target_distance, 0xd8);
CHECK_OFFSET(s_ease_input, facing, 0x118);
CHECK_OFFSET(s_ease_input, ground_velocity, 0x124);

void biped_lunge_step(s_ease_state *state, bool has_target, vector3f *target_velocity, point3f *target_position,
	s_ease_output *output, real target_distance, vector3f *facing, vector3f *velocity, point3f *position);

// Subtract platform motion from both velocities before limiting the target speed.
// Add it back only after the lunge has chosen the biped's velocity.
// @retail 0x1eb6f0
inline void biped_lunge_update_velocity(s_ease_input *input, s_ease_state *state, s_ease_output *output)
{
	/* Written this way to match the original's code. */
	s_ease_state *const *state_reference = &state;
	vector3f target_velocity = input->target_velocity;
	vector3f biped_velocity = input->ground_velocity;
	vector3f platform_velocity;
	bool on_platform = platform_get_velocity(input->support_object_index, &platform_velocity);
	if (on_platform == true)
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
	biped_lunge_step(*state_reference, input->has_lunge_target, &target_velocity, &input->target_position,
		output, input->target_distance, &input->facing, &biped_velocity, &input->position);
	if (on_platform)
	{
		s_ease_output *result = output;
		result->velocity.i += platform_velocity.i;
		result->velocity.j += platform_velocity.j;
		result->velocity.k += platform_velocity.k;
	}
}

static inline real distance_squared(point3f const *start, point3f const *end)
{
	real dx = start->x - end->x;
	real dy = start->y - end->y;
	real dz = start->z - end->z;
	return dz * dz + dy * dy + dx * dx;
}

// Advance one tick. Losing the target stops tracking but an active lunge keeps moving.
// @retail 0x1eb8a0
void biped_lunge_step(
	s_ease_state *state,
	bool has_target,
	vector3f *target_velocity,
	point3f *target_position,
	s_ease_output *output,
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
			real acceleration_distance = 0.5f * (step * k_lunge_acceleration_span);
			real step_third = step * (1.0f / k_lunge_acceleration_ticks);
			real braking_distance = 0.5f * ((step - step_third) * k_lunge_braking_ticks);
			real estimated_ticks = k_lunge_ramp_ticks;
			real cruise_distance = MAX(0.0f, distance - acceleration_distance - braking_distance);
			if (step > k_lunge_minimum_step)
			{
				real cruise_ticks = cruise_distance / step;

				estimated_ticks = cruise_ticks + k_lunge_ramp_ticks;
			}

			// Only a target moving away along the facing direction contributes to the lead.
			state->target_forward_speed = dot3f(target_velocity, facing);
			vector3f delta;
			vector3d_from_points3d(position, target_position, &delta);
			real lead_fraction = PIN(state->target_forward_speed * k_lunge_lead_speed_scale, 0.0f,
				k_lunge_max_target_speed) * k_lunge_lead_fraction_per_speed;
			real length = magnitude3d(&delta);
			if (length > k_lunge_minimum_step)
				vector3f_scale(&delta, target_distance / length, &delta);
			vector3f_scale(target_velocity, (g_game_time_globals->seconds_per_tick * estimated_ticks) * lead_fraction, &state->target_displacement);
			vector3f_add(&delta, &state->target_displacement, &delta);

			// Recompute travel time with the lead and cap the endpoint at the lunge limit.
			real led_distance = magnitude3d(&delta);
			real planned_distance = state->limit != 0.0f ? MIN(led_distance, state->limit) : led_distance;
			speed = state->fast ? k_fast_lunge_speed : k_lunge_speed;
			step = PIN(planned_distance * k_lunge_step_fraction, k_lunge_minimum_step, g_game_time_globals->seconds_per_tick * speed);
			acceleration_distance = 0.5f * (step * k_lunge_acceleration_span);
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
		// Track the current gap unless the distance limit fixed the endpoint.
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
		/* The biped lunges straight ahead if the direction differs from its facing by over 30 degrees. */
		if (dot3f(&state->direction, facing) < k_lunge_facing_cosine)
			state->direction = *facing;
	}

	// Work in units per tick. The first tick starts from rest.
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
		else if (!(state->braking || stopping_distance > remaining || (real)(state->duration_ticks - state->elapsed_ticks) <= k_lunge_final_ticks))
		{
			if (elapsed_ticks < k_lunge_gain_ticks)
			{
				vector3f_add_scaled(&displacement, &state->direction, MIN(step_gain, MAX(0.0f, step - MAX(0.0f, forward_step))), &output->velocity);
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
			// Remember the speed to shed and the gap when braking begins.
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
				// This branch leaves velocity in units per tick.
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

	// End on arrival or after the grace period, even if a moving target keeps receding.
	state->elapsed_ticks++;
	if (!finished && state->ticks_left > 0 && state->elapsed_ticks < state->duration_ticks + k_lunge_timeout_grace_ticks)
		output->flags &= ~k_move_end_mode;
	else
		output->flags |= k_move_end_mode;
}

// The animation and velocity callbacks receive the same movement records.
// @retail 0x1ec3f0
void biped_lunge_set_step_direction(s_unknown_object *input, s_unknown_output *output)
{
	if (((s_ease_input *)input)->has_lunge_target && ((s_ease_input *)input)->target_distance >= k_lunge_animation_distance)
		((s_biped_physics_move *)output)->direction = _move_forward;
}

/* Each set bit in bits disables the corresponding kill volume. */
s_kill_volume_globals *g_kill_volume_globals;

// Reserves the state in the game state memory. It is inactive until a map starts.
// @retail 0x1ec420
void kill_volumes_initialize(void)
{
	s_kill_volume_globals *globals = (s_kill_volume_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_kill_volume_globals));
	g_kill_volume_globals = globals;
	globals->enabled = false;
}

// @retail 0x1ec470
void kill_volumes_dispose(void)
{
	g_kill_volume_globals = 0;
}

// Every kill volume of a new map starts switched on.
// @retail 0x1ec480
void kill_volumes_begin_map(void)
{
	s_kill_volume_globals *globals = g_kill_volume_globals;
	memset(globals->bits, 0, sizeof(globals->bits));
	globals->enabled = true;
}

// @retail 0x1ec4b0
void kill_volumes_end_map(void)
{
	g_kill_volume_globals->enabled = false;
}

// A trigger volume without a kill volume stores NONE.
struct s_scenario_trigger_volume
{
	byte unknown00[0x40];
	short kill_volume_index;
	byte unknown42[2];
};
CHECK_OFFSET(s_scenario_trigger_volume, kill_volume_index, 0x40);
CHECK_SIZE(s_scenario_trigger_volume, 0x44);

// Switches on the kill volume that belongs to a trigger volume, for hs_evaluate_kill_volume_enable.
// @retail 0x1ec4c0
void kill_volume_clear_disable_flag(long trigger_volume_index)
{
	if (trigger_volume_index != NONE)
	{
		s_scenario_trigger_volume *entry = g_scenario->trigger_volume_entries + trigger_volume_index;
		if (entry->kill_volume_index != NONE)
		{
			g_kill_volume_globals->bits[entry->kill_volume_index >> k_kill_volume_word_shift] &=
				~(1 << (entry->kill_volume_index & k_kill_volume_bit_mask));
		}
	}
}

// The fallen state starts at biped offset 0x3ec, where a lunge stores ticks_left.
// Its platform transform is relative to the supporting node. start_time marks ragdoll activation.
struct s_biped_ragdoll_state
{
	point3f ground_normal;
	// The start test reads these counters as booleans. The updates count individual ticks.
	union
	{
		byte grounded_ticks;
		bool is_grounded;
	};
	byte contact_ticks;
	union
	{
		byte slow_ticks;
		bool is_slow;
	};
	byte fast_ticks;
	byte settled_ticks;
	union
	{
		byte is_on_static_ground;
		bool static_ground;
	};
	union
	{
		byte has_surface_velocity;
		bool surface_moves;
	};
	byte sphere_shape_index;
	long platform_object_index;
	long platform_node_index;
	transform4x3f platform_local_transform;
	vector3f previous_platform_velocity;
	long start_time;
	long hit_time;
	long hit_node_index;
	vector3f hit_direction;
};
CHECK_OFFSET(s_biped_ragdoll_state, grounded_ticks, 0xc);
CHECK_OFFSET(s_biped_ragdoll_state, platform_object_index, 0x14);
CHECK_OFFSET(s_biped_ragdoll_state, platform_node_index, 0x18);
CHECK_OFFSET(s_biped_ragdoll_state, platform_local_transform, 0x1c);
CHECK_OFFSET(s_biped_ragdoll_state, previous_platform_velocity, 0x50);
CHECK_OFFSET(s_biped_ragdoll_state, start_time, 0x5c);
CHECK_OFFSET(s_biped_ragdoll_state, hit_time, 0x60);
CHECK_OFFSET(s_biped_ragdoll_state, hit_node_index, 0x64);
CHECK_OFFSET(s_biped_ragdoll_state, hit_direction, 0x68);
CHECK_SIZE(s_biped_ragdoll_state, 0x74);

// Called when a biped enters the mode of a fallen body. The ground normal starts as straight up.
// @retail 0x1ec570
void biped_ragdoll_reset(s_biped_ragdoll_state *state)
{
	state->ground_normal = *(point3f *)g_real_math_up3d;
	state->contact_ticks = 0;
	state->grounded_ticks = 0;
	state->slow_ticks = 0;
	state->fast_ticks = 0;
	state->settled_ticks = 0;
	state->is_on_static_ground = 0;
	state->sphere_shape_index = 0;
	state->platform_object_index = NONE;
	state->platform_node_index = NONE;
	state->previous_platform_velocity = *g_real_math_zero_vector3d;
	state->has_surface_velocity = 0;
	state->hit_time = NONE;
	state->hit_node_index = NONE;
	state->hit_direction = *g_real_math_zero_vector3d;
	state->start_time = NONE;
}

// Rises from 0 to 1 in the 1.25 seconds after the ragdoll started; biped_ragdoll_scale_joints widens the
// joint limits by what is left. Returns 1 if no ragdoll has started.
// @retail 0x1ec5f0
real biped_ragdoll_get_settle_fraction(void *ragdoll)
{
	s_biped_ragdoll_state *state = (s_biped_ragdoll_state *)ragdoll;
	real result = 1.0f;
	if (state->start_time != NONE)
	{
		real elapsed = (g_game_time_globals->game_time - state->start_time) * g_game_time_globals->seconds_per_tick * k_ragdoll_settle_rate;
		result = PIN(elapsed, 0.0f, 1.0f);
	}
	return result;
}

// The weight falls from 1 to 0 over 0.15 seconds. biped_ragdoll_get_node_offset multiplies it by
// -0.125 to place the nodes below the bodies as the ragdoll starts.
// @retail 0x1ec640
real biped_ragdoll_node_offset_weight(void *ragdoll)
{
	s_biped_ragdoll_state *state = (s_biped_ragdoll_state *)ragdoll;
	real result = 0.0f;
	if (state->start_time != NONE)
	{
		result = (g_game_time_globals->game_time - state->start_time) * g_game_time_globals->seconds_per_tick * k_ragdoll_offset_fade_rate;
		result = PIN(1.0f - result, 0.0f, 1.0f);
	}
	return result;
}

// Whether a fallen biped may become a ragdoll: it lies on static ground that has no velocity of its own, and
// it either rests on it and is slow or has been settled for more than 0.2 seconds.
// @retail 0x1ecef0
bool biped_ragdoll_can_start(void *ragdoll)
{
	s_biped_ragdoll_state *state = (s_biped_ragdoll_state *)ragdoll;
	return state->static_ground && !state->surface_moves &&
		((state->is_grounded && state->is_slow) ||
		state->settled_ticks > real_to_long(g_game_time_globals->ticks_per_second * k_ragdoll_settle_seconds));
}

// Return the node and direction only if the fatal hit was recent enough to push the body.
// @retail 0x1ed430
bool biped_ragdoll_has_recent_hit(void *ragdoll, vector3f *direction, long *node_index)
{
	bool result = false;
	s_biped_ragdoll_state *state = (s_biped_ragdoll_state *)ragdoll;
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

// Tests an object against one kill volume per tick, so a result of false says nothing about the others. The
// tick and the object's index choose the volume. Volumes that are switched off are skipped.
// @retail 0x1ec500
bool kill_volume_is_object_inside(long object_index)
{
	s_loaded_scenario *scenario = g_scenario;
	bool result = false;
	if (scenario->kill_volume_count > 0)
	{
		long index = (g_game_time_globals->game_time + (object_index & 0xffff)) % scenario->kill_volume_count;
		if (!(g_kill_volume_globals->bits[index >> k_kill_volume_word_shift] & (1 << (index & k_kill_volume_bit_mask))))
		{
			/* Written this way to match the original's code. */
			short const *const volume_reference = &scenario->kill_volume_triggers[index];
			short const *const *reference = &volume_reference;
			word volume = **reference;
			if (volume != k_no_trigger_volume)
				result = trigger_volume_contains_object(object_index, (short)volume);
		}
	}
	return result;
}

// Releases a fallen biped from its platform. If its body left the physics world for the ride, it
// returns with the platform's velocity at the biped's position when that velocity is available.
// @retail 0x1ed340
void __stdcall biped_ragdoll_detach_platform(void *ragdoll, long object_index)
{
	/* Written this way to match the original's code. */
	long const *input_reference = &object_index;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	((s_biped_ragdoll_state *)ragdoll)->platform_object_index = NONE;
	((s_biped_ragdoll_state *)ragdoll)->platform_node_index = NONE;
	if (!TEST_FIELD_BIT(object->physics_active))
	{
		s_havok_component *component = (s_havok_component *)(g_havok_components->data +
			(object->havok_component_index & 0xffff) * (long)sizeof(s_havok_component));
		vector3f velocity;
		if (object_get_platform_velocity(*input_reference, &velocity, false))
		{
			object_store_velocities(object_index, &velocity, NULL, false);
			havok_object_set_velocity(object_index, &velocity, NULL, true);
			if (velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i > k_platform_wake_speed_squared)
			{
				object_set_physics_at_rest(object_index, false);
				object_wake_with_parents(object_index);
				object_request_late_update(object_index);
			}
		}
		object_physics_add_to_world(object_index);
		havok_component_rigid_bodies_activate(component);
	}
}

PRIVATE __forceinline long movement_counter_increment(byte ticks)
{
	long next = ticks + 1;
	if (next > k_max_support_ticks)
		next = k_max_support_ticks;
	return next;
}

// A tilt of 60 degrees or more breaks support.
PRIVATE inline bool direction_faces_up(vector3f const *direction)
{
	vector3f const *up = g_real_math_up3d;
	return dot3f(up, direction) > k_platform_up_cosine;
}

// Tracks support for a fallen biped using s_biped_physics_input.
// While attached, the biped follows its stored pose relative to a platform node. It detaches if the
// platform disappears or the biped's up axis tilts at least 60 degrees from vertical.
// input is cast at each use: with a typed local the original compiler makes other code.
// @retail 0x1ed4a0
void biped_ragdoll_update_support(s_biped_ragdoll_state *state, dword *output, byte const *input)
{
	s_havok_component *component = (s_havok_component *)(g_havok_components->data +
		(((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * (long)sizeof(s_havok_component));
	bool has_surface_velocity = component->rigid_bodies.data->surface_velocity_mode != 0;
	long support_contact_index = NONE;
	state->is_on_static_ground = 0;
	// Drop a vanished platform before trying to follow its node.
	if (state->platform_object_index != NONE && !object_try_get(state->platform_object_index, (dword)NONE))
		biped_ragdoll_detach_platform(state, ((s_havok_component *)(g_havok_components->data +
			(((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * (long)sizeof(s_havok_component)))->object_index);
	if (state->platform_object_index != NONE)
	{
		component = (s_havok_component *)(g_havok_components->data +
			(((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * (long)sizeof(s_havok_component));
		long object_index = component->object_index;
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		if (!(bool)((object->rigid_body_flags >> _physics_active_bit) & 1))
		{
			s_object_common_datum *platform = OBJECT_DATUM_AT(state->platform_object_index);
			transform4x3f matrix;
			matrix4x3_concatenate((transform4x3f *)((byte *)platform + platform->node_matrices_offset +
				(short)state->platform_node_index * (long)sizeof(transform4x3f)),
				&state->platform_local_transform, &matrix);
			state->grounded_ticks = direction_faces_up(&matrix.up) ? movement_counter_increment(state->grounded_ticks) : 0;
			// Project forward onto the support plane. A degenerate basis also ends the ride.
			if (state->grounded_ticks)
			{
				real projection = dot3f(&matrix.forward, &matrix.up);
				vector3f projected_up;
				vector3f_scale(&matrix.up, projection, &projected_up);
				vector3d_from_points3d((point3f *)&projected_up, (point3f *)&matrix.forward, &matrix.forward);
				if (vector3f_normalize_get_length(&matrix.up) == 0.0f)
					matrix.up = *g_real_math_up3d;
				if (vector3f_normalize_get_length(&matrix.forward) != 0.0f)
				{
					object_set_position_and_axes(object_index, &matrix.position, &matrix.forward, &matrix.up, NULL, false);
					state->ground_normal = *(point3f *)&matrix.up;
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
			component = (s_havok_component *)(g_havok_components->data +
				(((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * (long)sizeof(s_havok_component));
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
			s_havok_component_contact *contact;
			// After an airborne tick, use the new normal alone. Otherwise blend it with the last one.
			if (support_contact_index != NONE)
			{
				contact = &component->contacts.data[support_contact_index];
				if (contact_flags & k_contact_was_airborne)
					state->ground_normal = *(point3f *)&contact->normal;
				else
				{
					state->ground_normal.x += contact->normal.i;
					state->ground_normal.y += contact->normal.j;
					state->ground_normal.z += contact->normal.k;
				}
				vector3f_normalize_or_default((vector3f *)&state->ground_normal, g_real_math_up3d);
				found_support = true;
				state->is_on_static_ground = contact->component_b == NONE;
			}
			else
			{
				state->ground_normal = *(point3f *)g_real_math_up3d;
				found_support = false;
			}
			if (havok_component_any_rigid_body_active(component) && !found_support)
				goto clear_counters;
			// A body at rest keeps counting contact without starting a new platform ride.
			if (((s_biped_physics_input const *)input)->flags & k_contact_at_rest)
			{
				state->grounded_ticks = movement_counter_increment(state->grounded_ticks);
				goto increment_duration;
			}
			state->grounded_ticks = direction_faces_up((vector3f *)&state->ground_normal) ? movement_counter_increment(state->grounded_ticks) : 0;
			// Contact time can span several objects. Only the current contact must be
			// on the main body of the proposed platform.
			if (!state->grounded_ticks || state->contact_ticks < real_to_long(g_game_time_globals->ticks_per_second * k_platform_contact_seconds))
				goto increment_duration;
			long platform_index = ((s_biped_physics_input const *)input)->platform_object_index;
			if (platform_index == NONE || support_contact_index == NONE)
				goto increment_duration;
			component = (s_havok_component *)(g_havok_components->data +
				(((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * (long)sizeof(s_havok_component));
			contact = &component->contacts.data[support_contact_index];
			if (contact->object_index_b != platform_index)
				goto increment_duration;
			long object_index = component->object_index;
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			if (object->parent_index != NONE)
				goto increment_duration;
			s_object_common_datum *platform = OBJECT_DATUM_AT(platform_index);
			word definition_flags = ((s_object_definition *)g_tag_instances[platform->definition_index & 0xffff].bytes)->flags;
			if (!(bool)((definition_flags >> _object_carries_objects_bit) & 1) ||
				(bool)((definition_flags >> _object_prevents_platform_attachment_bit) & 1))
				goto increment_duration;
			long platform_component_index = platform->havok_component_index;
			if (platform_component_index == NONE)
				goto increment_duration;
			s_havok_component *platform_component = (s_havok_component *)(g_havok_components->data +
				(platform_component_index & 0xffff) * (long)sizeof(s_havok_component));
			long node_index = platform_component->signed_main_body_node_index;
			if (node_index == NONE || havok_component_main_body_index((s_small_index *)platform_component) != contact->signed_rigid_body_index_b)
				goto increment_duration;
			// Store the fallen pose relative to the main body so the platform can move it.
			transform4x3f const *node_matrix = object_node_transform(platform_index, (short)node_index);
			state->ground_normal = *(point3f *)&contact->normal;
			vector3f_normalize_or_default((vector3f *)&state->ground_normal, g_real_math_up3d);
			transform4x3f matrix;
			object_compute_world_transform(object_index, &matrix);
			matrix.up = *(vector3f *)&state->ground_normal;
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
	// A long enough rest suppresses the airborne flag even if ground contact lapses.
	if (!state->grounded_ticks && state->settled_ticks <= real_to_long(g_game_time_globals->ticks_per_second * k_ragdoll_settle_seconds))
		((s_biped_physics_result *)output)->flags |= k_contact_airborne;
	else
		((s_biped_physics_result *)output)->flags &= ~k_contact_airborne;
}

/* Test the larger spheres at their own offsets, leaving room for the contact margin.
   Return the last clear index or NONE.
   Kept separate from biped_ragdoll_update_motion to match the original's code. */
static __forceinline long biped_ragdoll_find_clear_sphere(byte const *input, s_biped_ragdoll_state *state)
{
	s_biped_movement_input const *movement = (s_biped_movement_input const *)input;
	real clearance = g_havok_contact_margin + k_sphere_test_clearance;
	long last_clear_index = NONE;
	hkTransform transform;
	transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
	transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
	transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();
	for (long index = state->sphere_shape_index + 1; index < k_fallen_sphere_count; index++)
	{
		s_physics_transformed_sphere const *shape =
			&((s_physics_transformed_sphere const *)movement->definition->dead_sphere_shapes.address)[index];
		real radius = MAX(g_havok_contact_margin, shape->a.radius - clearance);
		c_havok_sphere_shape sphere(radius);
		transform.m_translation.set(movement->position.x, movement->position.y, movement->position.z);
		transform.m_translation.m_quad = _mm_add_ps(transform.m_translation.m_quad, shape->b.transform[3]);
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
		if (!havok_shape_has_contact(&matrix, &sphere, movement->component_index, movement->value))
			last_clear_index = index;
	}
	return last_clear_index;
}

static inline bool movement_body_slot(short index, long *slot)
{
	if (index == NONE)
		return false;
	*slot = index;
	return true;
}

/* Samples the main body's velocity at a point. Returns false if there is no main body. */
static inline bool movement_point_sample(s_havok_component *component,
	point3f const *point, vector3f *velocity)
{
	long index;
	if (!movement_body_slot(havok_component_main_rigid_body_index_get(component), &index))
		return false;
	havok_component_rigid_body_point_velocity_get(velocity, index, component, point);
	return true;
}

// Converts s_biped_movement_input into the fallen biped's velocity in s_biped_physics_move.
// Ground friction and animation steering act before the platform velocity change is added.
// The calculation sets aside 40 percent of the surface velocity and restores it at the end.
// input is cast at each use: with a typed local the original compiler makes other code.
// @retail 0x1ec690
inline void biped_ragdoll_update_motion(byte const *input, s_biped_ragdoll_state *state, byte *output)
{
	bool has_platform_delta = false;
	s_havok_component *component = (s_havok_component *)(g_havok_components->data +
		(((s_biped_movement_input const *)input)->component_index & 0xffff) * (long)sizeof(s_havok_component));
	bool has_surface_velocity = component->rigid_bodies.data->surface_velocity_mode != 0;
	((s_biped_physics_move *)output)->velocity = ((s_biped_movement_input const *)input)->ground_velocity;
	vector3f platform_delta;
	vector3f surface_share;
	// Set aside part of the conveyor velocity before applying ground friction.
	if (has_surface_velocity)
	{
		vector3f const *source_velocity = (vector3f const *)&component->rigid_bodies.data->conveyor_motion;
		surface_share.i = source_velocity->i;
		surface_share.j = source_velocity->j;
		surface_share.k = source_velocity->k;
		surface_share.i *= k_surface_velocity_fraction;
		surface_share.j *= k_surface_velocity_fraction;
		surface_share.k *= k_surface_velocity_fraction;
		vector3d_from_points3d((point3f const *)&surface_share, (point3f const *)&((s_biped_physics_move *)output)->velocity,
			&((s_biped_physics_move *)output)->velocity);
	}
	// While riding, the platform sets the pose. Otherwise sample changes in support velocity.
	if (state->platform_object_index != NONE)
	{
		if (!object_try_get(state->platform_object_index, (dword)NONE))
			biped_ragdoll_detach_platform(state, ((s_havok_component *)(g_havok_components->data +
				(((s_biped_movement_input const *)input)->component_index & 0xffff) * (long)sizeof(s_havok_component)))->object_index);
	}
	else if (((s_biped_movement_input const *)input)->support_object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(((s_biped_movement_input const *)input)->support_object_index);
		s_havok_component *support_component = havok_component_get(object->havok_component_index);
		vector3f current_platform_velocity;
		if (movement_point_sample(support_component, (point3f *)&((s_biped_movement_input const *)input)->position, &current_platform_velocity))
		{
			vector3d_from_points3d((point3f const *)&state->previous_platform_velocity,
				(point3f const *)&current_platform_velocity, &platform_delta);
			has_platform_delta = length_sq3f(&state->previous_platform_velocity) > 0.0f;
			state->previous_platform_velocity = current_platform_velocity;
		}
	}
	else
		state->previous_platform_velocity = *g_real_math_zero_vector3d;
	// Skip friction only when both the original and adjusted velocities are rising fast enough.
	if (state->grounded_ticks && (k_ground_upward_speed > ((s_biped_physics_move *)output)->velocity.k ||
		k_ground_upward_speed > ((s_biped_movement_input const *)input)->ground_velocity.k))
	{
		real speed_y = ((s_biped_physics_move *)output)->velocity.j;
		real speed_x = ((s_biped_physics_move *)output)->velocity.i;
		real magnitude = (real)sqrt(speed_x * speed_x + speed_y * speed_y);
		real decrement = component_time_step() * k_ground_deceleration;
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
	// Rotate the animation velocity into world space and limit the horizontal change.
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
		vector2d_from_points2d((point2f const *)&((s_biped_movement_input const *)input)->ground_velocity, &desired, (point2f *)&delta);
		real length = magnitude2d(&delta);
		real acceleration = (((s_biped_movement_input const *)input)->low_flags & k_movement_airborne) ?
			((s_biped_movement_input const *)input)->direct_acceleration : ((s_biped_movement_input const *)input)->speed;
		real maximum = component_time_step() * acceleration;
		if (length > maximum)
			planar_scale(&delta, maximum / length, &delta);
		((s_biped_physics_move *)output)->velocity.i += delta.i;
		((s_biped_physics_move *)output)->velocity.j += delta.j;
	}
	// Count consecutive ticks in each speed range.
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
			s_havok_component *current = (s_havok_component *)(g_havok_components->data +
				(((s_biped_movement_input const *)input)->component_index & 0xffff) * (long)sizeof(s_havok_component));
			state->sphere_shape_index = (byte)selected;
			havok_object_rebuild_component(current->object_index, 0);
		}
	}
	long contact_count = component->contacts.size;
	if (contact_count)
	{
		long rigid_body_index = havok_component_main_rigid_body_index_get(component);
		bool only_support_contacts = true;
		for (long i = 0; i < contact_count; i++)
		{
			s_havok_component_contact *contact = &component->contacts.data[i];
			if (contact->component_b != NONE && contact->object_index_b != ((s_biped_movement_input const *)input)->support_object_index)
			{
				only_support_contacts = false;
				break;
			}
		}
		// Reset on lost or conflicting contact or a missing main body. Excess speed only pauses the timer.
		if (only_support_contacts && rigid_body_index != NONE)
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
	if (has_platform_delta)
		vector3f_add(&platform_delta, &((s_biped_physics_move *)output)->velocity, &((s_biped_physics_move *)output)->velocity);
	if (has_surface_velocity)
		vector3f_add(&((s_biped_physics_move *)output)->velocity, &surface_share, &((s_biped_physics_move *)output)->velocity);
}
