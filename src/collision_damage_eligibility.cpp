// @flags /O2 /arch:SSE /Gr
/* COLLISION_DAMAGE_ELIGIBILITY.CPP: whether objects are in a state that animation may
   drive (collision_damage_object_is_eligible, collision_damage_pair_is_eligible) */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

struct s_animated_object
{
	byte unknown000[0x3dc];
	char state;
};

struct s_animated_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_animated_object *object;
};

static inline s_animated_object_header *animated_object_header_get(long object_index)
{
	return &((s_animated_object_header *)g_object_headers->data)[object_index & 0xffff];
}

/* a biped in state 6 */
static inline bool object_biped_in_state6(long object_index)
{
	s_animated_object_header *header = animated_object_header_get(object_index);
	bool result = false;

	if (((1 << header->type) & 1) && header->object->state == 6)
	{
		result = true;
	}
	return result;
}

// Allows collision damage unless the object is a biped in the melee lunge mode.
// @retail 0x1dac00
long collision_damage_object_is_eligible(long object_index)
{
	bool local_1 = false;
	s_animated_object_header *local_0 = animated_object_header_get(object_index);
	if (((1 << local_0->type) & 1) && local_0->object->state == 6)
		local_1 = true;
	return !local_1;
}

// Allows damage between two objects only when neither is a lunging biped.
// @retail 0x1dac40
long collision_damage_pair_is_eligible(long object_index, long other_object_index)
{
	if (object_biped_in_state6(object_index) || object_biped_in_state6(other_object_index))
	{
		return false;
	}
	return true;
}
