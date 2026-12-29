// @flags /O2 /arch:SSE /Gr
/* Puts a state that came over the network into an object of this machine. The parts of the state are
   those that simulation_object_collect_changes gathers on the other side. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "tag_links.h"
#include "object_datum.h"
#include "globals.h"
#include "simulation_objects.h"
#include "object_tag_definitions.h"
#include "simulation_object_correction_choice.h"
#include "simulation_object_motion.h"
#include "damage.h"
#include "object_attachment.h"
#include "object_baked_lighting.h"
#include "layout_checks.h"
#include "object_queries.h"

enum
{
	k_orientation_or_velocity_mask = k_object_orientation_flag | k_object_linear_velocity_flag | k_object_angular_velocity_flag,
	k_clear_item_rest_on_object = 0xbf
};

// Items keep their flags immediately after the common object fields.
struct s_item_flags_view
{
	s_object_common_datum object;
	byte flags_low;
};
CHECK_OFFSET(s_item_flags_view, flags_low, 0x12c);

void object_set_region_states(long index, byte const *states);

// Returns the live object with this index. The update looks it up again for vitality and for constraints.
PRIVATE s_object_common_datum *simulation_object_get_update_target(long index)
{
	return OBJECT_DATUM_AT(index);
}

// Applies the fields sent by the host to the object. mask selects them with the k_object_..._flag bits of
// simulation_object_state.h, and state_address is the address of an s_simulation_object_state.
// An attached object follows its parent instead of taking motion updates. The definition parameter is unused.
// @retail 0xa6430
void simulation_object_apply_state(c_object_type_definition const *definition, long mask, long object_index,
	long state_address)
{
	s_simulation_object_state *state = (s_simulation_object_state *)state_address;
	if ((mask & k_object_dead_flag) && state->dead_byte)
		damage_force_object_death(object_index);

	// A null pointer leaves that part of the motion out of the correction.
	if ((mask & k_object_position_flag) || (mask & k_orientation_or_velocity_mask))
	{
		// Byte addressing preserves the order of the object loads to match the original's code.
		byte *header = g_object_headers->data + (object_index & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum);
		byte *object = *(byte **)(header + (long)offsetof(s_object_header_datum, object));
		if (((s_object_common_datum *)object)->parent_index == NONE)
		{
			point3f const *position = NULL;
			vector3f const *forward = NULL;
			vector3f const *up = NULL;
			vector3f const *linear = NULL;
			vector3f const *angular = NULL;
			if (mask & k_object_position_flag)
			{
				position = &state->position;
				// A position update clears the flag that says an item rests on another object.
				if ((1 << header[(long)offsetof(s_object_header_datum, type)]) & k_object_item_mask)
					object[(long)offsetof(s_item_flags_view, flags_low)] &= (long)k_clear_item_rest_on_object;
			}
			if (mask & k_object_orientation_flag)
			{
				forward = &state->forward;
				up = &state->up;
			}
			if (mask & k_object_linear_velocity_flag)
				linear = &state->linear_velocity;
			if (mask & k_object_angular_velocity_flag)
				angular = &state->angular_velocity;

			long motion_source = simulation_unit_is_local_on_client(object_index, _control_fallback_driver) ?
				_motion_for_local_unit : _motion_from_host;
			long selection = simulation_object_choose_correction(object_index, motion_source, position);
			simulation_object_correct_motion(selection, object_index, linear, motion_source, position, forward, up, angular);
		}
	}

	// Scale and damage can change even while the object is attached.
	if (mask & k_object_scale_flag)
		object_change_scale(object_index, state->scale, 0.0f);

	// The host sends body and shield vitality with a flag for each that says whether recharge is allowed.
	// It sends no stun duration. A blocked recharge becomes one tick of stun.
	if (mask & k_object_body_vitality_flag)
	{
		short body_stun_ticks = state->can_recharge_body == 0;
		s_object_common_datum *object = simulation_object_get_update_target(object_index);
		object->body_vitality_bits = state->body_vitality_bits;
		object->body_stun_ticks = body_stun_ticks;
	}
	if (mask & k_object_shield_vitality_flag)
		object_set_shield_vitality(object_index, state->shield_vitality, state->can_recharge_shield == 0);

	// Region and constraint updates require counts that match the object's regions and the model's joints.
	if (mask & k_object_regions_flag)
	{
		long region_count;
		object_get_region_arrays(object_index, &region_count, NULL, NULL, NULL);
		// The local region count is read first and the received count taken by reference
		// to match the original's code. The received count is a byte.
		long const &expected = state->region_count;
		if (region_count == expected)
			object_set_region_states(object_index, state->region_states);
	}
	if (mask & k_object_constraints_flag)
	{
		s_object_common_datum *object = simulation_object_get_update_target(object_index);
		s_object_definition const *object_definition =
			(s_object_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		long joint_count = 0;
		if (object_definition->model_tag_index != NONE)
		{
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[object_definition->model_tag_index & k_tag_index_mask].bytes;
			if (model->damage_info_count > 0)
				joint_count = model->damage_info->joint_count;
		}

		// Wake the object when the update reports broken or loose joints.
		if (state->joint_count == joint_count)
		{
			word broken = state->broken_constraint_mask;
			if (broken || state->loosened_constraint_mask)
			{
				word loosened = state->loosened_constraint_mask;
				damage_apply_constraint_changes(object_index, broken, loosened);
				object_set_physics_at_rest(object_index, false);
			}
		}
	}
}
