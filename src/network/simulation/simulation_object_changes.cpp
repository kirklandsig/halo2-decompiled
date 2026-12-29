// @flags /O2 /arch:SSE /Gr
/* Collects changes from a live object and compares saved object states within network tolerances.
   A saved state is what the object's network entity keeps between updates (s_simulation_object_state), not a saved game.
   Start at simulation_object_collect_changes to follow an update from the live object.
   simulation_object_states_match clears the position, axes, velocities, scale, vitality and smoothing fields
   in both copies even when the comparison fails. Smoothing lets the displayed object
   catch up gradually after a correction from another machine. */

#include "simulation_object_state.h"
#include "simulation_player_control_encoding.h"
#include "model_tag.h"
#include "tag_links.h"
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
#define k_scale_step 0.07874016f
#define k_body_vitality_step 0.007874016f
#define k_shield_vitality_step 0.011811024f

CHECK_OFFSET(s_damage_region_choice, damage_state, 1);

// REPLICATED_OBJECT reads the same object pointer as OBJECT_DATUM_AT(index).
// The object headers are indexed by byte offset to match the original's code.
#define REPLICATED_OBJECT(index) \
	(*(s_object_common_datum **)((byte *)g_object_headers->data + (long)offsetof(s_object_header_datum, object) + \
	((index) & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum)))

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

// Updates the saved state for the requested fields and returns a mask of differences. flags and the result
// use the k_object_..._flag bits of simulation_object_state.h. Attached objects
// skip position and axes. Region and constraint comparisons each require matching counts.
// The definition parameter is unused.
// @retail 0xa5e70
long simulation_object_collect_changes(long object_index, long flags, long state_pointer, c_object_type_definition const *definition)
{
	s_simulation_object_state *state = (s_simulation_object_state *)state_pointer;
	s_object_common_datum *object = REPLICATED_OBJECT(object_index);
	long changed = 0;

	// Body depletion determines whether the object counts as dead.
	// Bit 2 of vitality_flags is the object's body_depleted field.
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
			// Positions are clamped to the bounds of the world before comparison.
			s_structure_bsp_tag *world = g_loaded_level_section;
			point3f position;
			position.x = PIN_REAL(object->position.x, world->bounds[0].lo, world->bounds[0].hi);
			position.y = PIN_REAL(object->position.y, world->bounds[1].lo, world->bounds[1].hi);
			position.z = PIN_REAL(object->position.z, world->bounds[2].lo, world->bounds[2].hi);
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

	// Speed limits preserve the direction of each velocity.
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
		if (state->body_vitality != vitality || state->can_recharge_body != can_recharge)
		{
			state->body_vitality = vitality;
			state->can_recharge_body = can_recharge;
			changed |= (long)k_object_body_vitality_flag;
		}
	}

	if (flags & k_object_shield_vitality_flag)
	{
		real vitality = PIN_REAL(object->shield_vitality, 0.f, k_maximum_shield_vitality);
		bool can_recharge = object->shield_stun_ticks == 0;
		if (state->shield_vitality != vitality || state->can_recharge_shield != can_recharge)
		{
			state->shield_vitality = vitality;
			state->can_recharge_shield = can_recharge;
			changed |= (long)k_object_shield_vitality_flag;
		}
	}

	// A region is a part of the model. A change to one region marks the whole set for transmission.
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
			// This form stands to match the original's code.
			// The current and saved permutation arrays precede one s_damage_region_choice per region.
			// entry reads s_damage_region_choice::damage_state as a signed byte. The unsigned
			// s_region_permutation_choice below has the same offsets and size.
			entry += count * (long)k_region_permutation_array_count + (long)offsetof(s_region_permutation_choice, damage_state);
			for (long n = count; n > 0; n--)
			{
				// This form stands to match the original's code.
				if (*saved_damage != *entry)
				{
					// This form stands to match the original's code.
					*saved_damage = *entry;
					changed |= (long)k_object_regions_flag;
				}
				// This form stands to match the original's code.
				entry += (long)sizeof(s_region_permutation_choice);
				saved_damage++;
			}
		}
	}

	// The first damage entry in the model sets the width of both constraint masks.
	if (flags & k_object_constraints_flag)
	{
		s_object_definition *object_definition =
			(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		long joint_count = 0;
		if (object_definition->model_tag_index != NONE)
		{
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[object_definition->model_tag_index & k_tag_index_mask].bytes;
			if (model->damage_info_count > 0)
			{
				joint_count = model->damage_info->joint_count;
			}
		}

		if (state->joint_count == joint_count)
		{
			word saved_breaks = state->broken_constraint_mask;
			word current_breaks = object->broken_constraint_mask;
			if (saved_breaks != current_breaks || state->loosened_constraint_mask != (word)object->loosened_constraint_mask)
			{
				// A difference counts even if the saved masks already include every broken or loose constraint.
				state->broken_constraint_mask = current_breaks | saved_breaks;
				state->loosened_constraint_mask |= (word)object->loosened_constraint_mask;
				changed |= (long)k_object_constraints_flag;
			}
		}
	}

	return changed;
}

// Returns true if position, axes, velocities, scale and vitality agree within network tolerances.
// Rounded positions may differ by one step per axis. Packed up axes and velocity directions may differ
// by about 13 degrees. Forward angles, scale and vitality must differ by less than one step each.
// Speeds must differ by less than one logarithmic step. Two speeds below k_motion_minimum_speed
// always match, regardless of direction.
// Both copies lose these fields and the smoothing block even after a mismatch.
// Flags, regions and constraints remain for the caller. Only the compare_states methods of the object types
// call this function, and nothing in the game's source calls those.
// @retail 0xa7180
bool simulation_object_states_match(long first_address, long second_address, c_object_type_definition const *definition)
{
	s_simulation_object_entity_state *first = (s_simulation_object_entity_state *)first_address;
	s_simulation_object_entity_state *second = (s_simulation_object_entity_state *)second_address;
	bool result = simulation_positions_close(k_motion_position_bits,
		first->position.n, second->position.n);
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

	result = result && direction_and_length_match(&first->linear_velocity, &second->linear_velocity,
		k_motion_minimum_speed, k_motion_maximum_speed, k_linear_speed_bits);
	second->linear_velocity = *g_real_math_zero_vector3d;
	first->linear_velocity = *g_real_math_zero_vector3d;
	result = result && direction_and_length_match(&first->angular_velocity, &second->angular_velocity,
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
