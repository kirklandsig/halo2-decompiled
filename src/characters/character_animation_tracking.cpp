// @flags /O2 /arch:SSE /Gr
/* Moves a character along with its animation instead of by its controls, in the two animation modes of
   e_biped_physics_mode (unit_record.h): the velocity that keeps the body where the animation has it, and the checks
   on how far it strays. Start at character_physics_track_animation_motion at the end, which does the work of each
   tick. The two functions after s_animation_tracking_state begin and end tracking.
   character_physics_choose_vertical_direction chooses
   between up, down and idle in the vertical mode. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "slot_handler.h"
#include "physlib_components.h"
#include "object_transforms.h"
#include "vector_products.h"
#include <math.h>
#include "character_animation_tracking.h"
#include "character_motion_input.h"
#include "vector_magnitudes.h"

/* Speeds in world units per second, the tolerance in world units */
#define k_animation_exit_speed_threshold 1.0f
#define k_animation_alignment_tolerance 0.1f
#define k_animation_velocity_correction_speed 0.5f

/* Reads the first three lanes of a physics engine vector. */
static inline void local_vector3d_from_physlib(vector3f *vector, s_physlib_vector4 const *physlib_vector)
{
	vector->i = (*physlib_vector)(0);
	vector->j = (*physlib_vector)(1);
	vector->k = (*physlib_vector)(2);
}

/* Writes vector times scale to result, which can be the same vector. */
static inline void local_scale3d(vector3f const *vector, real scale, vector3f *result)
{
	result->i = vector->i;
	result->j = vector->j;
	result->k = vector->k;

	result->i *= scale;
	result->j *= scale;
	result->k *= scale;
}

/* Gives the velocity of one of the component's bodies, or zero for a fixed one. */
static inline void local_rigid_body_linear_velocity_get(long rigid_body_index, s_physlib_component *component, vector3f *velocity)
{
	c_physlib_rigid_body_view *rigid_body = physlib_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		local_vector3d_from_physlib(velocity, &rigid_body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

/* What the two animation modes remember between updates. It follows the header of the character's physics state.
   s_animation_driven_biped in biped_airborne_and_motion.cpp describes the same fields as part of the biped. */
struct s_animation_tracking_state
{
	point3f point; /* Starts at the object's world position. character_physics_update_contacts stores the body's position here. */
	vector3f offset; /* Moves the character once, at the next update, if has_pending_offset is set. */
	vector3f velocity; /* Of the animation at the last update. */
	c_animation_in_graph animation_id; /* At the last update. */
	bool is_vertical; /* Set in _biped_physics_vertical_animation. */
	bool has_pending_offset;
};

// Starts tracking at the object's world position, with no previous animation. With is_vertical the vertical control
// also chooses the movement direction. The stores through volatile pointers match the original's code.
// @retail 0x1fc2f0
void character_physics_begin_animation_tracking(s_animation_tracking_state *tracking, point3f const *point, bool is_vertical)
{
	tracking->offset = *g_real_math_zero_vector3d;
	tracking->point = *point;
	tracking->has_pending_offset = false;
	tracking->velocity = *g_real_math_zero_vector3d;
	*(volatile bool *)&tracking->is_vertical = is_vertical;
	*(volatile short *)&tracking->animation_id.graph_index = NONE;
	*(volatile short *)&tracking->animation_id.index = NONE;
}

/* Ends tracking. An object without a parent takes its body's position. If the last animation speed
   and the body's velocity component along that direction both exceed 1, the body loses the smaller
   of that component and the animation speed minus 1. */
// @retail 0x1fc350
void character_physics_end_animation_tracking(long object_index, s_animation_tracking_state *tracking)
{
	s_physlib_object *physlib_object = physlib_object_get(object_index);
	s_physlib_component *component = physlib_component_get(physlib_object->physlib_component_index);

	transform4x3f matrix;
	physlib_component_object_matrix_get(component, &matrix);

	s_slot_object_view *object = object_get(object_index);
	if (object->parent_index == NONE)
		object_set_position_and_axes(object_index, &matrix.position, NULL, NULL, NULL, false);

	vector3f *velocity = &tracking->velocity;
	vector3f linear_velocity;
	real animation_speed = vector3f_normalize_get_length(velocity);

	if (animation_speed > k_animation_exit_speed_threshold)
	{
		local_rigid_body_linear_velocity_get(k_character_root_rigid_body_index, component, &linear_velocity);

		// The three unused copies stand to match the original's code. The dot product reads linear_velocity directly.
		real linear_i = linear_velocity.i;
		real linear_j = linear_velocity.j;
		real linear_k = linear_velocity.k;

		real speed_along_animation =
			((vector3f volatile *)velocity)->k * linear_velocity.k +
			((vector3f volatile *)velocity)->j * linear_velocity.j +
			((vector3f volatile *)velocity)->i * linear_velocity.i;

		if (speed_along_animation > k_animation_exit_speed_threshold)
		{
			animation_speed -= k_animation_exit_speed_threshold;
			if (speed_along_animation > animation_speed)
				speed_along_animation = animation_speed;

			vector3f correction;
			local_scale3d(velocity, speed_along_animation, &correction);

			linear_velocity.i -= correction.i;
			linear_velocity.j -= correction.j;
			linear_velocity.k -= correction.k;

			physlib_component_rigid_body_linear_velocity_set(k_character_root_rigid_body_index, component, &linear_velocity);
		}
	}
}

// Chooses the direction of the movement animation in the vertical mode: up, down or idle, by the sign of the
// vertical control. In the other animation mode the direction stays as it was.
// @retail 0x1fc620
void character_physics_choose_vertical_direction(s_biped_physics_move *move,
	s_animation_tracking_state const *tracking, s_biped_movement_input const *input)
{
	if (tracking->is_vertical)
	{
		if (input->control.k < 0.0f)
			move->direction = _movement_direction_down;
		else if (input->control.k > 0.0f)
			move->direction = _movement_direction_up;
		else
			move->direction = _movement_direction_idle;
	}
}

// Requests the end of the mode if the same animation goes on but has drifted too far from the body.
// Also places the character once if an offset is pending, relative to the object's world position.
// @retail 0x1fc660
void character_physics_check_animation_alignment(s_animation_tracking_state *tracking,
	s_character_physics_motion_input const *input, s_biped_physics_move *output)
{
	if (tracking->animation_id.graph_index == input->animation_id.graph_index &&
		tracking->animation_id.index == input->animation_id.index)
	{
		vector3f delta;

		vector3d_from_points3d(&input->target_position, &input->physics_origin, &delta);
		if (length_sq3f(&delta) > k_animation_alignment_tolerance * k_animation_alignment_tolerance)
			output->flags |= k_move_end_mode;
	}
	if (tracking->has_pending_offset)
	{
		output->placement.x = input->position.x + tracking->offset.i;
		output->placement.y = input->position.y + tracking->offset.j;
		output->placement.z = input->position.z + tracking->offset.k;
		output->placed = true;
		tracking->has_pending_offset = false;
	}
}

/* Computes the velocity needed to reach the next animation position in one tick.
   If the animation is unchanged and the required velocity differs from the animation velocity by at least 0.5
   times the tick length in seconds, the result is the animation velocity plus 0.5 units per second toward the
   required velocity, even if less would do.
   The animation is unchanged if tracking still holds it from the last update. */
// @retail 0x1fc4b0
void character_physics_track_animation_motion(s_animation_tracking_state *tracking,
	s_biped_physics_move *output, s_character_physics_motion_input const *input)
{
	vector3f velocity;
	vector3f delta;
	real correction_threshold;

	// Check against the previous animation before recording this tick's animation below.
	// Taking the address keeps the tracking pointer on the stack for the alignment check.
	s_animation_tracking_state *const *tracking_reference = &tracking;
	character_physics_check_animation_alignment(*tracking_reference, input, output);

	// Find the velocity that would reach the next animation position in one tick.
	real tick_seconds = g_game_time_globals->seconds_per_tick;
	long ticks_per_second = g_game_time_globals->ticks_per_second;
	vector3f_add_scaled((vector3f const *)&input->target_position, &input->target_velocity_vector, tick_seconds, &velocity);
	vector3d_from_points3d(&input->physics_origin, (point3f const *)&velocity, &velocity);
	local_scale3d(&velocity, (real)ticks_per_second, &velocity);

	// For the same animation, a velocity error at or above the threshold gets a fixed correction.
	vector3d_from_points3d((point3f const *)&input->target_velocity_vector, (point3f const *)&velocity, &delta);
	(void)delta.i; /* This otherwise unused read stands to match the original's code. */
	real length_squared = length_sq3f(&delta);
	correction_threshold = g_game_time_globals->seconds_per_tick * k_animation_velocity_correction_speed;
	if (!(correction_threshold * correction_threshold > length_squared) &&
		tracking->animation_id.graph_index == input->animation_id.graph_index &&
		tracking->animation_id.index == input->animation_id.index)
	{
		real scale = correction_threshold / ((real)sqrt(length_squared) * g_game_time_globals->seconds_per_tick);

		vector3f correction;
		local_scale3d(&delta, scale, &correction);
		output->velocity.i = input->target_velocity_vector.i + correction.i;
		output->velocity.j = input->target_velocity_vector.j + correction.j;
		output->velocity.k = input->target_velocity_vector.k + correction.k;
	}
	else
	{
		output->velocity = velocity;
	}
	tracking->velocity = input->target_velocity_vector;
	tracking->animation_id = input->animation_id;
}
