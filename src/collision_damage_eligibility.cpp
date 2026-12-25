// @flags /O2 /arch:SSE /Gr
/* Decides whether a collision may do damage: a biped in a melee lunge neither takes nor causes any. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "collision_damage_eligibility.h"

/* the part of an object read here; in a biped, state is the physics mode, and 6 is a melee lunge */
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

/* whether the object is a biped (type 0) in a melee lunge */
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

// Allows collision damage unless the object is a biped in a melee lunge. The test of object_biped_in_state6
// is written out here to match the original's code.
// @retail 0x1dac00
long collision_damage_object_is_eligible(long object_index)
{
	bool is_lunging = false;
	s_animated_object_header *header = animated_object_header_get(object_index);
	if (((1 << header->type) & 1) && header->object->state == 6)
		is_lunging = true;
	return !is_lunging;
}

// Allows damage between two objects unless one of them is a biped in a melee lunge.
// @retail 0x1dac40
long collision_damage_pair_is_eligible(long object_index, long other_object_index)
{
	if (object_biped_in_state6(object_index) || object_biped_in_state6(other_object_index))
	{
		return false;
	}
	return true;
}
