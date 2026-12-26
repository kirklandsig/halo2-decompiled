// @flags /O2 /arch:SSE /Gr
/* Decides whether a collision may do damage: a biped in a melee lunge neither takes nor causes any. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "unit_record.h"
#include "collision_damage_eligibility.h"

static inline s_object_header_datum *collision_damage_object_header_get(long object_index)
{
	return &((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff];
}

static inline bool object_is_lunging_biped(long object_index)
{
	s_object_header_datum *header = collision_damage_object_header_get(object_index);
	bool result = false;

	if (((1 << header->type) & k_object_biped_flag) &&
		(char)((s_biped_record *)header->object)->physics_mode == _biped_physics_lunge)
	{
		result = true;
	}
	return result;
}

// Allows collision damage unless the object is a biped in a melee lunge. The test of object_is_lunging_biped
// is written out here to match the original's code.
// @retail 0x1dac00
long collision_damage_object_is_eligible(long object_index)
{
	bool is_lunging = false;
	s_object_header_datum *header = collision_damage_object_header_get(object_index);
	if (((1 << header->type) & k_object_biped_flag) &&
		(char)((s_biped_record *)header->object)->physics_mode == _biped_physics_lunge)
		is_lunging = true;
	return !is_lunging;
}

// Allows damage between two objects unless one of them is a biped in a melee lunge.
// @retail 0x1dac40
long collision_damage_pair_is_eligible(long object_index, long other_object_index)
{
	if (object_is_lunging_biped(object_index) || object_is_lunging_biped(other_object_index))
	{
		return false;
	}
	return true;
}
