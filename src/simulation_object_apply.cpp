// @flags /O2 /arch:SSE /Gr
/* How a state that came over the network is put into an object of this machine. The parts of the state are
   those that simulation_object_collect_changes gathers on the other side. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "object_datum.h"
#include "globals.h"
#include "simulation_objects.h"
#include "object_tag_definitions.h"
#include "simulation_object_correction_choice.h"
#include "simulation_object_motion.h"
#include "damage.h"
#include "object_attachment.h"
#include "object_baked_lighting.h"
#include "object_queries.h"

void object_set_region_states(long index, byte const *states);

PRIVATE byte *simulation_object_get_update_target(long index)
{
	return (byte *)OBJECT_DATUM_AT(index);
}

// Applies the fields selected by mask in the shared object state.
// Attached objects skip motion updates (0x36). For other objects, simulation_object_choose_correction
// decides how to apply the motion.
// @retail 0xa6430
void simulation_object_state_take_over(c_object_type_definition const *definition, long mask, long object_index, long state_address)
{
	s_simulation_object_state *state = (s_simulation_object_state *)state_address;
	if ((mask & 1) && state->dead_byte)
		damage_force_object_death(object_index);
	if ((mask & 2) || (mask & 0x34))
	{
		byte *header = g_object_headers->data + (object_index & 0xffff) * 12;
		byte *object = *(byte **)(header + 8);
		if (((s_object_common_datum *)object)->parent_index == NONE)
		{
			point3f const *position = NULL;
			vector3f const *forward = NULL;
			vector3f const *up = NULL;
			vector3f const *linear = NULL;
			vector3f const *angular = NULL;
			if (mask & 2)
			{
				position = &state->position;
				// A position update clears the flag that says an item rests on another object.
				if ((1 << header[3]) & k_object_item_mask)
					object[0x12c] &= 0xbf;
			}
			if (mask & 4)
			{
				forward = &state->forward;
				up = &state->up;
			}
			if (mask & 0x10) linear = &state->linear_velocity;
			if (mask & 0x20) angular = &state->angular_velocity;
			long mode = simulation_unit_is_local_on_client(object_index, 0) ? 1 : 0;
			long selection = simulation_object_choose_correction(object_index, mode, position);
			simulation_object_correct_motion(selection, object_index, linear, mode, position, forward, up, angular);
		}
	}
	if (mask & 8)
		object_change_scale(object_index, state->scale, 0.0f);
	if (mask & 0x40)
	{
		short value = state->can_recharge_body == 0;
		byte *object = simulation_object_get_update_target(object_index);
		((s_object_common_datum *)object)->body_vitality_bits = state->body_vitality_bits;
		((s_object_common_datum *)object)->body_stun_ticks = value;
	}
	if (mask & 0x80)
		object_set_shield_vitality(object_index, state->shield_vitality, state->can_recharge_shield == 0);
	// Region and constraint updates each require a count that matches the local model.
	if (mask & 0x100)
	{
		long region_count;
		object_get_region_arrays(object_index, &region_count, NULL, NULL, NULL);
		// The reference to the region count and the order of reads match the original's code.
		long const &expected = state->region_count;
		if (region_count == expected)
			object_set_region_states(object_index, state->region_states);
	}
	if (mask & 0x200)
	{
		byte *object = simulation_object_get_update_target(object_index);
		s_object_definition const *definition = (s_object_definition const *)g_tag_instances[((s_object_common_datum *)object)->definition_index & 0xffff].bytes;
		long count = 0;
		if (definition->model_tag_index != NONE)
		{
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & 0xffff].bytes;
			if (model->damage_info_count > 0)
				count = model->damage_info->joint_count;
		}
		if (state->joint_count == count)
		{
			word first = state->broken_constraint_mask;
			if (first || state->loosened_constraint_mask)
			{
				word second = state->loosened_constraint_mask;
				damage_apply_constraint_changes(object_index, first, second);
				object_set_physics_at_rest(object_index, false);
			}
		}
	}
}
