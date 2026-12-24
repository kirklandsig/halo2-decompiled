// @flags /O2 /arch:SSE /Gr
/* CHARACTER_ANIMATION_TRACKING.CPP: a tracked point (an aim or look target) and its
   updates */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "slot_handler.h"
#include "havok_components.h"
#include "bitstream_vectors.h"
#include "object_default_placement.h"
#include "vector_products.h"
#include <math.h>

void havok_component_object_matrix_get(s_havok_component *component, transform4x3f *result);
void havok_component_rigid_body_linear_velocity_set(long rigid_body_index, s_havok_component *component, vector3f const *velocity);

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

/* where a point lies: two indices that the tracking copies together */
struct s_tracking_location
{
	short graph_index;
	short animation_index;
};

struct s_tracked_point
{
	point3f point;
	vector3f offset;
	vector3f velocity;
	s_tracking_location location;
	bool is_vertical;
	bool has_pending_offset;
};

// Starts tracking at the current position, clears past motion and records whether movement is vertical.
// @retail 0x1fc2f0
void character_physics_begin_animation_tracking(s_tracked_point *tracked, point3f const *point, bool unknown)
{
	tracked->offset = *g_real_math_zero_vector3d;
	tracked->point = *point;
	tracked->has_pending_offset = false;
	tracked->velocity = *g_real_math_zero_vector3d;
	*(volatile bool *)&tracked->is_vertical = unknown;
	*(volatile short *)&tracked->location.graph_index = NONE;
	*(volatile short *)&tracked->location.animation_index = NONE;
}

/* Updates an object's position from Havok state and adjusts its rigid-body linear velocity. */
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
	real magnitude = vector3f_normalize_get_length(velocity);

	if (magnitude > 1.0f)
	{
		local_rigid_body_linear_velocity_get(0, component, &linear_velocity);

		real linear_i = linear_velocity.i;
		real linear_j = linear_velocity.j;
		real linear_k = linear_velocity.k;

		real dot =
			((vector3f volatile *)velocity)->k * linear_velocity.k +
			((vector3f volatile *)velocity)->j * linear_velocity.j +
			((vector3f volatile *)velocity)->i * linear_velocity.i;

		if (dot > 1.0f)
		{
			magnitude -= 1.0f;
			if (dot > magnitude)
				dot = magnitude;

			vector3f correction;
			local_scale3d(velocity, dot, &correction);

			linear_velocity.i -= correction.i;
			linear_velocity.j -= correction.j;
			linear_velocity.k -= correction.k;

			havok_component_rigid_body_linear_velocity_set(0, component, &linear_velocity);
		}
	}
}

struct s_tracking_source
{
	byte unknown00[0x28];
	bool is_vertical;
};

struct s_tracking_target
{
	byte unknown00[0xe4];
	real vertical_control;
};

struct s_tracking_result
{
	long unknown0;
	long direction;
};

// Selects up, down or idle from the vertical control input when vertical motion is enabled.
// @retail 0x1fc620
void character_physics_choose_vertical_direction(s_tracking_result *result, s_tracking_source const *source, s_tracking_target const *target)
{
	if (source->is_vertical)
	{
		if (target->vertical_control < 0.0f)
			result->direction = 0xb;
		else if (target->vertical_control > 0.0f)
			result->direction = 0xa;
		else
			result->direction = 1;
	}
}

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

// Flags excessive drift during the same animation and applies any pending position offset once.
// @retail 0x1fc660
void character_physics_check_animation_alignment(s_tracked_point *tracked, s_tracking_state const *state, s_tracking_output *output)
{
	if (tracked->location.graph_index == state->location.graph_index && tracked->location.animation_index == state->location.animation_index)
	{
		vector3f delta;

		vector3d_from_points3d(&state->target_position, &state->physics_origin, &delta);
		if (length_sq3f(&delta) > 0.1f * 0.1f)
			output->flags |= 4;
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

/* the tracked velocity, its change limited to half a unit per second */
// @retail 0x1fc4b0
void character_physics_track_animation_motion(s_tracked_point *tracked, s_tracking_output *output, s_tracking_state const *state)
{
	vector3f velocity;
	vector3f delta;
	real limit;

	s_tracked_point *const *tracked_reference = &tracked;
	character_physics_check_animation_alignment(*tracked_reference, state, output);
	real rate = g_game_time_globals->rate;
	long ticks = g_game_time_globals->ticks_per_second;
	vector3f_add_scaled((vector3f const *)&state->target_position, &state->velocity, rate, &velocity);
	vector3d_from_points3d(&state->physics_origin, (point3f const *)&velocity, &velocity);
	local_scale3d(&velocity, (real)ticks, &velocity);
	vector3d_from_points3d((point3f const *)&state->velocity, (point3f const *)&velocity, &delta);
	(void)delta.i; /* no-code read: retail gives the i change its own register ahead of j and k; match-only form */
	real length_squared = length_sq3f(&delta);
	limit = g_game_time_globals->rate * 0.5f;
	if (!(limit * limit > length_squared) &&
		tracked->location.graph_index == state->location.graph_index &&
		tracked->location.animation_index == state->location.animation_index)
	{
		real scale = limit / ((real)sqrt(length_squared) * g_game_time_globals->rate);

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

struct s_actor_aim_unit
{
	byte unknown000[0x212];
	char current_weapon_index;
	byte unknown213[0x218 - 0x213];
	long weapons[4];
};

bool weapon_barrel_get_position(long weapon_index, short barrel_index, point3f *point);
void unit_get_eye_position(long unit_index, point3f *position);

PRIVATE inline bool actor_weapon_position(long unit_index, point3f *position)
{
	s_actor_aim_unit *unit = (s_actor_aim_unit *)object_get(unit_index);
	short slot = unit->current_weapon_index;
	bool result = false;

	if (slot != NONE)
	{
		long weapon_index = unit->weapons[slot];
		if (weapon_index != NONE)
			result = weapon_barrel_get_position(weapon_index, 0, position);
	}
	return result;
}

/* Uses a weapon marker when available, otherwise the unit or actor origin. */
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
		*position = *(point3f *)((byte *)actor + 0x22c);
	}
}
