// @flags /O2 /arch:SSE /Gr
/* Estimates the bits that the smallest waiting part of an update takes, for the state of a multiplayer match and
   for the state that all objects share. The network code gets this size together with the relevance of the update.
   An update sends only the groups of fields that changed. It carries a presence bit for every group, which tells
   the reader whether that group follows. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_update_minimum_size.h"
#include "game_engine_globals_update.h"

enum
{
	k_no_update_bits = 0x7fffffff, /* larger than every estimate, for no waiting group so far */
	k_velocity_flags = k_object_linear_velocity_flag | k_object_angular_velocity_flag
};

// The estimate for each group: the presence bits of the whole update plus the group's own bits.
// For the state of a match, which game_engine_globals_write_update writes (game_engine_state_sync.cpp).
enum
{
	k_teams_update_bits = k_match_update_field_count + 69,  // 41 for the five masks, 28 for team indices of 4 bits
	k_round_state_update_bits = k_match_update_field_count + 2,
	k_game_finished_update_bits = k_match_update_field_count + 1,
	k_current_round_update_bits = k_match_update_field_count + 5,
	k_round_timer_update_bits = k_match_update_field_count + 16
};

// For the state of an object, which simulation_object_write_update writes (simulation_objects.cpp). The orientation and
// the velocity vary in size there, and no form of either takes exactly the bits of its estimate.
enum
{
	k_position_update_bits = k_object_update_field_count + 3 * 16,
	k_orientation_update_bits = k_object_update_field_count + 21,  // written in 9 bits if upright, in 26 if not
	k_scale_update_bits = k_object_update_field_count + 7,
	k_velocity_update_bits = k_object_update_field_count + 23,  // written in 1 bit if nearly still, else in 28 (linear) or 26 (angular)
	k_vitality_update_bits = k_object_update_field_count + 8 + 1,  // the body or the shield, and whether it can recharge
	k_dead_update_bits = k_object_update_field_count + 1,
	k_regions_update_bits = k_object_update_field_count + 4 + 16 * 3,  // a count and the damage stages of 16 regions
	k_constraints_update_bits = k_object_update_field_count + 5 + 2 * 16  // a count of joints and two masks of them
};

// Returns the estimate for the smallest waiting group of s_game_engine_globals_update, or zero if none waits.
// The bits of *flags_pointer (k_match_update_teams and the rest) tell which groups wait.
// The team estimate is fixed at 74 bits, but the real size varies from 46 to 82. The writer sends 5 presence bits,
// 41 bits of masks and a team index of 4 bits for each of the up to nine bases marked in assigned_bases.
// A game type with fields of its own adds their presence bits to the result. The definition is not used.
// @retail 0xa4950
long game_engine_globals_minimum_update_bits(c_game_engine_entity_definition const *definition, dword *flags_pointer)
{
	dword flags = *flags_pointer;
	long result = k_no_update_bits;

	if (flags & k_match_update_teams)
		result = k_teams_update_bits;
	if ((flags & k_match_update_round_state) && result > k_round_state_update_bits)
		result = k_round_state_update_bits;
	if ((flags & k_match_update_game_finished) && result > k_game_finished_update_bits)
		result = k_game_finished_update_bits;
	if ((flags & k_match_update_round_number) && result > k_current_round_update_bits)
		result = k_current_round_update_bits;
	if ((flags & k_match_update_round_timer) && result > k_round_timer_update_bits)
		result = k_round_timer_update_bits;
	if (result == k_no_update_bits)
		result = 0;
	return result;
}

// Writes the estimate for the smallest waiting group of the fields that all objects share to *result_pointer,
// or zero if none waits. The definition is not used. The actual encoding can vary. For example,
// the constraint estimate allows two 16-bit masks, but each mask uses one bit per joint.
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
