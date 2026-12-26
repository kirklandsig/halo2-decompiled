// @flags /O2 /arch:SSE /Gr
/* Moves a character along with its animation instead of by its controls (the physics modes 4 and 5): the
   velocity that keeps the body where the animation has it, and the checks on how far it strays. Also the
   point that an actor aims from. */

#include "base_definitions.h"
#include "actor_datum.h"
#include "globals.h"
#include "real_math_types.h"
#include "slot_handler.h"
#include "havok_components.h"
#include "unit_record.h"
#include "object_transforms.h"
#include "vector_products.h"
#include <math.h>
#include "character_animation_tracking.h"
#include "render_light_setup.h"
#include "weapons.h"
#include "unit_eye_position.h"

enum
{
	k_character_root_rigid_body_index = 0,
	_movement_direction_idle = 1,
	_movement_direction_up = 0xa,
	_movement_direction_down = 0xb,
	k_weapon_primary_barrel_index = 0
};

#define k_animation_exit_speed_threshold 1.0f
#define k_animation_alignment_tolerance 0.1f
#define k_physics_move_end_mode_flag 4
#define k_animation_velocity_correction_speed 0.5f

static inline void local_vector3d_from_havok(vector3f *vector, hkVector4 const *havok)
{
	vector->i = (*havok)(0);
	vector->j = (*havok)(1);
	vector->k = (*havok)(2);
}

static inline void local_scale3d(vector3f const *vector, real scale, vector3f *result)
{
	result->i = vector->i;
	result->j = vector->j;
	result->k = vector->k;

	result->i *= scale;
	result->j *= scale;
	result->k *= scale;
}

static inline void local_rigid_body_linear_velocity_get(long rigid_body_index, s_havok_component *component, vector3f *velocity)
{
	hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		local_vector3d_from_havok(velocity, &rigid_body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// As in c_animation_in_graph, graph_index is NONE for the character's own graph
// or an index into its inheritance list. animation_index selects an animation in that graph.
struct s_tracking_location
{
	short graph_index;
	short animation_index;
};

/* The state of physics modes 4 and 5: the position of the body, an offset to apply once, and the velocity and
   the animation of the last update. is_vertical is set in mode 5. s_animation_driven_biped starts its
   extension after point.x, which already lies in s_biped_record. */
struct s_tracked_point
{
	point3f point;
	vector3f offset;
	vector3f velocity;
	s_tracking_location location;
	bool is_vertical;
	bool has_pending_offset;
};

// Start tracking at the object's world position, with no previous animation. Mode 5 also takes the movement direction
// from the vertical control. The stores through volatile pointers match the original's code.
// @retail 0x1fc2f0
void character_physics_begin_animation_tracking(s_tracked_point *tracked, point3f const *point, bool is_vertical)
{
	tracked->offset = *g_real_math_zero_vector3d;
	tracked->point = *point;
	tracked->has_pending_offset = false;
	tracked->velocity = *g_real_math_zero_vector3d;
	*(volatile bool *)&tracked->is_vertical = is_vertical;
	*(volatile short *)&tracked->location.graph_index = NONE;
	*(volatile short *)&tracked->location.animation_index = NONE;
}

/* An unparented object takes its body's position when tracking ends. If the last animation speed
   and the body's velocity component along that direction both exceed 1, the body loses the smaller
   of that component and the animation speed minus 1. */
// @retail 0x1fc350
void character_physics_end_animation_tracking(long object_index, s_tracked_point *tracked)
{
	s_havok_object *havok_object = havok_object_get(object_index);
	s_havok_component *component = havok_component_get(havok_object->havok_component_index);

	transform4x3f matrix;
	havok_component_object_matrix_get(component, &matrix);

	s_slot_object_view *object = object_get(object_index);
	if (object->parent_index == NONE)
		object_set_position_and_axes(object_index, &matrix.position, NULL, NULL, NULL, false);

	vector3f *velocity = &tracked->velocity;
	vector3f linear_velocity;
	real animation_speed = vector3f_normalize_get_length(velocity);

	if (animation_speed > k_animation_exit_speed_threshold)
	{
		local_rigid_body_linear_velocity_get(k_character_root_rigid_body_index, component, &linear_velocity);

		// The compiler keeps these copies separate from the volatile direction reads.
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

			havok_component_rigid_body_linear_velocity_set(k_character_root_rigid_body_index, component, &linear_velocity);
		}
	}
}

/* the end of s_tracked_point */
struct s_tracking_source
{
	byte unknown00[0x28];
	bool is_vertical;
};

/* the vertical control in the input of the character physics */
struct s_tracking_target
{
	byte unknown00[0xe4];
	real vertical_control;
};

/* the start of the move that the character physics computes */
struct s_tracking_result
{
	long flags;
	long direction;
};

// Vertical animations use the sign of the vertical control to choose up, down or idle.
// @retail 0x1fc620
void character_physics_choose_vertical_direction(s_tracking_result *result,
	s_tracking_source const *source, s_tracking_target const *target)
{
	if (source->is_vertical)
	{
		if (target->vertical_control < 0.0f)
			result->direction = _movement_direction_down;
		else if (target->vertical_control > 0.0f)
			result->direction = _movement_direction_up;
		else
			result->direction = _movement_direction_idle;
	}
}

/* The input of the character physics, as the tracking reads it: where the body is (physics_origin), and where
   the animation has it, with what velocity and in which animation. */
struct s_tracking_state
{
	byte unknown00[0x2c];
	point3f physics_origin;
	point3f target_position;
	vector3f velocity;
	s_tracking_location location;
	byte unknown54[0xe8 - 0x54];
	vector3f world_origin;
};

/* the move that the character physics computes, as the tracking writes it */
struct s_tracking_output
{
	dword flags;
	byte unknown04[0xc - 0x4];
	vector3f velocity;
	byte unknown18[0x54 - 0x18];
	bool has_placement;
	byte unknown55[3];
	point3f point;
};

// Request the end of the mode if the same animation has drifted too far from the body.
// A queued offset still applies once, relative to the object's world position.
// @retail 0x1fc660
void character_physics_check_animation_alignment(s_tracked_point *tracked,
	s_tracking_state const *state, s_tracking_output *output)
{
	if (tracked->location.graph_index == state->location.graph_index &&
		tracked->location.animation_index == state->location.animation_index)
	{
		vector3f delta;

		vector3d_from_points3d(&state->target_position, &state->physics_origin, &delta);
		if (length_sq3f(&delta) > k_animation_alignment_tolerance * k_animation_alignment_tolerance)
			output->flags |= k_physics_move_end_mode_flag;
	}
	if (tracked->has_pending_offset)
	{
		output->point.x = state->world_origin.i + tracked->offset.i;
		output->point.y = state->world_origin.j + tracked->offset.j;
		output->point.z = state->world_origin.k + tracked->offset.k;
		output->has_placement = true;
		tracked->has_pending_offset = false;
	}
}

/* Aims the body at the animation's predicted position one tick ahead. If the animation is unchanged
   and the required velocity differs from the animation velocity by at least 0.5 times the tick length
   in seconds, the correction is exactly 0.5 units per second, even if less would do. */
// @retail 0x1fc4b0
void character_physics_track_animation_motion(s_tracked_point *tracked,
	s_tracking_output *output, s_tracking_state const *state)
{
	vector3f velocity;
	vector3f delta;
	real correction_threshold;

	// Check against the previous animation before recording this tick's animation below.
	// Taking the address keeps the tracking pointer on the stack for the alignment check.
	s_tracked_point *const *tracked_reference = &tracked;
	character_physics_check_animation_alignment(*tracked_reference, state, output);

	// Find the velocity that would reach the next animation position in one tick.
	real tick_seconds = g_game_time_globals->seconds_per_tick;
	long ticks_per_second = g_game_time_globals->ticks_per_second;
	vector3f_add_scaled((vector3f const *)&state->target_position, &state->velocity, tick_seconds, &velocity);
	vector3d_from_points3d(&state->physics_origin, (point3f const *)&velocity, &velocity);
	local_scale3d(&velocity, (real)ticks_per_second, &velocity);

	// For the same animation, a velocity error at or above the threshold gets a fixed correction.
	vector3d_from_points3d((point3f const *)&state->velocity, (point3f const *)&velocity, &delta);
	(void)delta.i; /* Keep this otherwise unused read, to match the original's code. */
	real length_squared = length_sq3f(&delta);
	correction_threshold = g_game_time_globals->seconds_per_tick * k_animation_velocity_correction_speed;
	if (!(correction_threshold * correction_threshold > length_squared) &&
		tracked->location.graph_index == state->location.graph_index &&
		tracked->location.animation_index == state->location.animation_index)
	{
		real scale = correction_threshold / ((real)sqrt(length_squared) * g_game_time_globals->seconds_per_tick);

		vector3f correction;
		local_scale3d(&delta, scale, &correction);
		output->velocity.i = state->velocity.i + correction.i;
		output->velocity.j = state->velocity.j + correction.j;
		output->velocity.k = state->velocity.k + correction.k;
	}
	else
	{
		output->velocity = velocity;
	}
	tracked->velocity = state->velocity;
	tracked->location = state->location;
}

/* gets the muzzle of the weapon that the unit uses; false without a weapon */
PRIVATE inline bool actor_weapon_position(long unit_index, point3f *position)
{
	s_unit_record *unit = (s_unit_record *)object_get(unit_index);
	short slot = unit->current_weapon_index;
	bool result = false;

	if (slot != NONE)
	{
		long weapon_index = unit->weapon_object_indices[slot];
		if (weapon_index != NONE)
			result = weapon_barrel_get_position(weapon_index, k_weapon_primary_barrel_index, position);
	}
	return result;
}

/* Uses the weapon holder's muzzle when weapon_holder_index is set, falling back to the unit's eyes.
   Otherwise uses the unit's own muzzle or its head position last recorded by the actor. */
// @retail 0x1fc710
void actor_get_aim_origin(long actor_index, point3f *position)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->weapon_holder_index != NONE)
	{
		if (!actor_weapon_position(actor->weapon_holder_index, position))
			unit_get_eye_position(actor->unit_index, position);
	}
	else if (!actor_weapon_position(actor->unit_index, position))
	{
		*position = actor->head_position;
	}
}
