// @flags /O2 /arch:SSE /Gr
/* Collect changes from a live object into its saved network state. Separately, compare two saved
   states at transmission precision, clearing the fields compared in both copies. */

#include "simulation_object_state.h"
#include "simulation_player_control_encoding.h"
#include "model_tag.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "object_regions.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <math.h>
#include <string.h>
#include "simulation_position_encoding.h"
#include "bitstream_reading_and_writing.h"
#include "bitstream_vectors.h"

enum { _vitality_body_depleted_bit = 2 };

// Clamp to the ranges in simulation_object_write_update before comparing with the saved state.
#define k_maximum_object_scale 10.f
#define k_maximum_body_vitality 1.f
#define k_minimum_body_vitality -1.f
#define k_maximum_shield_vitality 3.f
#define k_motion_maximum_speed_squared 122500.f
#define k_motion_maximum_angular_speed_squared 900.f

// One step in each transmitted range.
#define k_scale_step 0.07874015718698502f
#define k_body_vitality_step 0.007874015718698502f
#define k_shield_vitality_step 0.011811023578047752f

/* Positions are clamped to the world bounds before comparison. */
struct s_position_bounds
{
	byte unknown00[0x34];
	real x_min;
	real x_max;
	real y_min;
	real y_max;
	real z_min;
	real z_max;
};

CHECK_OFFSET(s_position_bounds, x_min, 0x34);
CHECK_OFFSET(s_region_permutation_choice, damage_state, 1);

// The object headers are indexed by byte offset to match the original's code.
#define REPLICATED_OBJECT(index) \
	(*(s_object_common_datum **)((byte *)g_object_headers->data + (long)offsetof(s_object_header_datum, object) + \
	((index) & 0xffff) * (long)sizeof(s_object_header_datum)))

#define PIN_REAL(value, minimum, maximum) ((minimum) > (value) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

// Shortens a vector that is longer than the limit to that length.
static void scale_vector(vector3f *vector, real limit_squared, real limit)
{
	real length_squared = vector->k * vector->k + vector->j * vector->j + vector->i * vector->i;
	if (length_squared > limit_squared)
	{
		real scale = limit / (real)sqrt(length_squared);
		vector->i = vector->i * scale;
		vector->j = vector->j * scale;
		vector->k = vector->k * scale;
	}
}

class c_object_type_definition;

#define CLOSE(a, b) (fabs((a) - (b)) < k_real_epsilon)

// Updates the saved state for the requested fields and returns a mask of differences. Attached objects
// skip position and axes. Region and constraint comparisons each require matching counts.
// The definition parameter is unused.
// @retail 0xa5e70
long simulation_object_collect_changes(long object_index, long flags, long state_pointer, c_object_type_definition const *definition)
{
	s_simulation_object_state *state = (s_simulation_object_state *)state_pointer;
	s_object_common_datum *object = REPLICATED_OBJECT(object_index);
	long changed = 0;

	// Body depletion determines whether the object counts as dead.
	if (flags & k_object_dead_flag)
	{
		bool body_depleted = (object->vitality_flags >> (long)_vitality_body_depleted_bit) & 1;
		if (state->dead != body_depleted)
		{
			state->dead = body_depleted;
			changed = k_object_dead_flag;
		}
	}

	// Only unattached objects report their own position and orientation.
	if (object->parent_index == NONE)
	{
		if (flags & k_object_position_flag)
		{
			s_position_bounds *bounds = (s_position_bounds *)g_loaded_level_section;
			point3f position;
			position.x = PIN_REAL(object->position.x, bounds->x_min, bounds->x_max);
			position.y = PIN_REAL(object->position.y, bounds->y_min, bounds->y_max);
			position.z = PIN_REAL(object->position.z, bounds->z_min, bounds->z_max);
			if (!(CLOSE(state->position.x, position.x) &&
				CLOSE(state->position.y, position.y) &&
				CLOSE(state->position.z, position.z)))
			{
				state->position = position;
				changed |= (long)k_object_position_flag;
			}
		}

		if (flags & k_object_orientation_flag)
		{
			if (!(CLOSE(state->forward.i, object->forward.i) &&
				CLOSE(state->forward.j, object->forward.j) &&
				CLOSE(state->forward.k, object->forward.k) &&
				CLOSE(state->up.i, object->up.i) &&
				CLOSE(state->up.j, object->up.j) &&
				CLOSE(state->up.k, object->up.k)))
			{
				state->forward = object->forward;
				state->up = object->up;
				changed |= (long)k_object_orientation_flag;
			}
		}
	}

	if (flags & k_object_scale_flag)
	{
		real scale = PIN_REAL(object->scale, 0.f, k_maximum_object_scale);
		if (state->scale != scale)
		{
			state->scale = scale;
			changed |= (long)k_object_scale_flag;
		}
	}

	// Cap speed without changing the direction of either velocity.
	if (flags & k_object_linear_velocity_flag)
	{
		vector3f vector = object->linear_velocity;
		scale_vector(&vector, k_motion_maximum_speed_squared, k_motion_maximum_speed);
		if (!(CLOSE(state->linear_velocity.i, vector.i) &&
			CLOSE(state->linear_velocity.j, vector.j) &&
			CLOSE(state->linear_velocity.k, vector.k)))
		{
			state->linear_velocity = vector;
			changed |= (long)k_object_linear_velocity_flag;
		}
	}

	if (flags & k_object_angular_velocity_flag)
	{
		vector3f vector = object->angular_velocity;
		scale_vector(&vector, k_motion_maximum_angular_speed_squared, k_motion_maximum_angular_speed);
		if (!(CLOSE(state->angular_velocity.i, vector.i) &&
			CLOSE(state->angular_velocity.j, vector.j) &&
			CLOSE(state->angular_velocity.k, vector.k)))
		{
			state->angular_velocity = vector;
			changed |= (long)k_object_angular_velocity_flag;
		}
	}

	// Body and shield can resume recharging before their vitality changes.
	if (flags & k_object_body_vitality_flag)
	{
		real vitality = PIN_REAL(object->body_vitality, k_minimum_body_vitality, k_maximum_body_vitality);
		bool can_recharge = object->body_stun_ticks == 0;
		if (state->body_vitality != vitality || state->body_recharge_enabled != can_recharge)
		{
			state->body_vitality = vitality;
			state->body_recharge_enabled = can_recharge;
			changed |= (long)k_object_body_vitality_flag;
		}
	}

	if (flags & k_object_shield_vitality_flag)
	{
		real vitality = PIN_REAL(object->shield_vitality, 0.f, k_maximum_shield_vitality);
		bool can_recharge = object->shield_stun_ticks == 0;
		if (state->shield_vitality != vitality || state->shield_recharge_enabled != can_recharge)
		{
			state->shield_vitality = vitality;
			state->shield_recharge_enabled = can_recharge;
			changed |= (long)k_object_shield_vitality_flag;
		}
	}

	// A change to one region marks the whole set for transmission.
	if (flags & k_object_regions_flag)
	{
		s_object_common_datum *current = REPLICATED_OBJECT(object_index);
		// The volatile read of the region offset matches the original's code. The offset is measured in bytes from
		// the start of the object.
		signed char *entry = (signed char *)current + *(short volatile *)&current->region_permutations_offset;
		long count = current->region_permutations_size / (long)k_region_permutation_bytes;
		if (state->region_count == count && count > 0)
		{
			byte *saved_damage = state->region_states;
			// The current and saved permutation arrays precede the per-region damage states.
			entry += count * (long)k_region_permutation_array_count + (long)offsetof(s_region_permutation_choice, damage_state);
			for (long n = count; n > 0; n--)
			{
				if (*saved_damage != *entry)
				{
					*saved_damage = *entry;
					changed |= (long)k_object_regions_flag;
				}
				entry += (long)sizeof(s_region_permutation_choice);
				saved_damage++;
			}
		}
	}

	// The first damage entry in the model sets the width of both constraint masks.
	if (flags & k_object_constraints_flag)
	{
		s_object_definition *object_definition =
			(s_object_definition *)g_tag_instances[*(dword *)&object->definition_index & 0xffff].bytes;
		long joint_count = 0;
		if (object_definition->model_tag_index != NONE)
		{
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[object_definition->model_tag_index & 0xffff].bytes;
			if (model->damage_info_count > 0)
			{
				joint_count = model->damage_info->joint_count;
			}
		}

		if (state->joint_count == joint_count)
		{
			word saved_breaks = state->broken_constraint_mask;
			word current_breaks = *(word *)&object->broken_constraint_mask;
			if (saved_breaks != current_breaks || state->loosened_constraint_mask != *(word *)&object->loosened_constraint_mask)
			{
				// A difference counts even if the saved masks already include every broken or loose constraint.
				state->broken_constraint_mask = current_breaks | saved_breaks;
				state->loosened_constraint_mask |= *(word *)&object->loosened_constraint_mask;
				changed |= (long)k_object_constraints_flag;
			}
		}
	}

	return changed;
}

// Compare motion, scale and vitality at transmission precision. Both copies lose these fields and
// the smoothing block even after a mismatch. Flags, regions and constraints remain for the caller.
// @retail 0xa7180
bool simulation_object_states_match(long first_address, long second_address, c_object_type_definition const *definition)
{
	s_entity_data *first = (s_entity_data *)first_address;
	s_entity_data *second = (s_entity_data *)second_address;
	bool result = simulation_positions_close(k_motion_position_bits,
		(real const *)&first->position, (real const *)&second->position);
	second->position = *g_real_math_origin3d;
	first->position = second->position;
	result = result && forward_and_up_match(&first->forward, &first->up, &second->forward, &second->up);
	second->forward = *g_real_math_zero_vector3d;
	first->forward = *g_real_math_zero_vector3d;
	second->up = *g_real_math_zero_vector3d;
	first->up = *g_real_math_zero_vector3d;
	result = result && fabs(second->scale - first->scale) < k_scale_step;
	second->scale = 0.0f;
	first->scale = 0.0f;

	result = result && vectors_match_when_encoded(&first->linear_velocity, &second->linear_velocity,
		k_motion_minimum_speed, k_motion_maximum_speed, k_linear_speed_bits);
	second->linear_velocity = *g_real_math_zero_vector3d;
	first->linear_velocity = *g_real_math_zero_vector3d;
	result = result && vectors_match_when_encoded(&first->angular_velocity, &second->angular_velocity,
		k_motion_minimum_speed, k_motion_maximum_angular_speed, k_angular_speed_bits);
	second->angular_velocity = *g_real_math_zero_vector3d;
	first->angular_velocity = *g_real_math_zero_vector3d;

	result = result && fabs(second->body_vitality - first->body_vitality) < k_body_vitality_step;
	second->body_vitality = 0.0f;
	first->body_vitality = 0.0f;
	result = result && fabs(second->shield_vitality - first->shield_vitality) < k_shield_vitality_step;
	second->shield_vitality = 0.0f;
	first->shield_vitality = 0.0f;
	memset(first->smoothing, 0, sizeof(first->smoothing));
	memset(second->smoothing, 0, sizeof(second->smoothing));
	return result;
}
