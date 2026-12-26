// @flags /O2 /arch:SSE /Gr
/* The size of the smallest part of an update that waits to be sent, for the state of a multiplayer match and
   for the state that all objects share. The network code gets this size together with the relevance of the
   update. Also finds the damage info of an object's model. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_update_minimum_size.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "model_tag.h"

enum
{
	k_no_update_bits = 0x7fffffff,
	k_teams_flag = 0x1,
	k_round_state_flag = 0x2,
	k_game_finished_flag = 0x4,
	k_current_round_flag = 0x8,
	k_round_timer_flag = 0x10,
	k_velocity_flags = k_object_linear_velocity_flag | k_object_angular_velocity_flag
};

// Each estimate includes the presence bits for all fields in its group.
enum
{
	k_teams_update_bits = 0x4a,
	k_round_state_update_bits = 7,
	k_game_finished_update_bits = 6,
	k_current_round_update_bits = 10,
	k_round_timer_update_bits = 21,
	k_position_update_bits = 0x3a,
	k_orientation_update_bits = 0x1f,
	k_scale_update_bits = 0x11,
	k_velocity_update_bits = 0x21,
	k_vitality_update_bits = 0x13,
	k_dead_update_bits = 0xb,
	k_regions_update_bits = 0x3e,
	k_constraints_update_bits = 0x2f
};

// Estimates the smallest pending part of s_game_engine_globals_update, including five presence bits.
// The team estimate is fixed at 74 bits even though the team mask controls how many indices are sent.
// No pending shared part gives zero. Game types account for their extra fields separately.
// @retail 0xa4950
long game_engine_globals_minimum_update_bits(c_game_engine_entity_definition const *definition, dword *flags_pointer)
{
	dword flags = *flags_pointer;
	long result = k_no_update_bits;

	if (flags & k_teams_flag)
		result = k_teams_update_bits;
	if ((flags & k_round_state_flag) && result > k_round_state_update_bits)
		result = k_round_state_update_bits;
	if ((flags & k_game_finished_flag) && result > k_game_finished_update_bits)
		result = k_game_finished_update_bits;
	if ((flags & k_current_round_flag) && result > k_current_round_update_bits)
		result = k_current_round_update_bits;
	if ((flags & k_round_timer_flag) && result > k_round_timer_update_bits)
		result = k_round_timer_update_bits;
	if (result == k_no_update_bits)
		result = 0;
	return result;
}

// Gets the size in bits of the smallest part of an object that waits to be sent, or 0 for none. Each size
// includes ten presence bits for body depletion, position, orientation, scale, linear and angular velocity,
// body and shield vitality, model regions and constraints, in that order.
// @retail 0xa6900
void s_object_update_flags::object_minimum_update_bits(long *result_pointer, c_object_type_definition const *definition) const
{
	long result = k_no_update_bits;

	if (flags & k_object_position_flag)
		result = k_position_update_bits;
	if ((flags & k_object_orientation_flag) && result > k_orientation_update_bits)
		result = k_orientation_update_bits;
	if ((flags & k_object_scale_flag) && result > k_scale_update_bits)
		result = k_scale_update_bits;
	if ((flags & k_velocity_flags) && result > k_velocity_update_bits)
		result = k_velocity_update_bits;
	if ((flags & k_object_body_vitality_flag) && result > k_vitality_update_bits)
		result = k_vitality_update_bits;
	if ((flags & k_object_shield_vitality_flag) && result > k_vitality_update_bits)
		result = k_vitality_update_bits;
	if ((flags & k_object_dead_flag) && result > k_dead_update_bits)
		result = k_dead_update_bits;
	if ((flags & k_object_regions_flag) && result > k_regions_update_bits)
		result = k_regions_update_bits;
	if ((flags & k_object_constraints_flag) && result > k_constraints_update_bits)
		result = k_constraints_update_bits;
	if (result == k_no_update_bits)
		result = 0;
	*result_pointer = result;
}

// Gets the address of the damage info in the model of an object, or 0 when it has none.
// @retail 0xd5b60
long object_get_damage_info(long object_index)
{
	long result = 0;

	if (object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;

		if (definition->model_tag_index != NONE)
		{
			s_model_tag_view *tag = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & 0xffff].bytes;
			if (tag->damage_info_count > 0)
				result = (long)tag->damage_info;
		}
	}
	return result;
}
