// @flags /O2 /arch:SSE /Gr
/* Tests whether an object that is kept from dying has no health left, for scripts that ask this about an
   object or about AI actors. */

#include "base_definitions.h"
#include "globals.h"
#include "object_vitality_floor.h"
#include "simulation_update_minimum_size.h"

/* the part of an object read here: its health, and the flag that a script sets to keep it from dying */
struct s_object_vitality_floor_view
{
	byte unknown00[0xec];
	real body_vitality;
	byte unknownf0[0x10a - 0xf0];
	word unknown10a : 14;
	word is_death_protected : 1;
	word unknown10a_15 : 1;
};

struct s_vitality_object_header
{
	byte unknown00[8];
	s_object_vitality_floor_view *object;
};

/* the start of the damage info in an object's model, which object_get_damage_info returns */
struct s_damage_protection_definition
{
	byte unknown0 : 7;
	byte prevents_death : 1;
};

// Tests whether the object is kept from dying, by a script or by its model, and has no health left.
// Damage leaves such an object 0.0001 of its health, so 0.0002 or less counts as none.
// @retail 0xdc310
bool object_is_at_vitality_floor(long object_index)
{
	bool result = false;

	if (object_index != NONE)
	{
		s_object_vitality_floor_view *object = ((s_vitality_object_header *)g_object_headers->data)[object_index & 0xffff].object;
		s_damage_protection_definition *definition = (s_damage_protection_definition *)object_get_damage_info(object_index);

		if (TEST_FIELD_BIT(object->is_death_protected) || (definition && TEST_FIELD_BIT(definition->prevents_death)))
		{
			if (0.0002f >= object->body_vitality)
				result = true;
		}
	}

	return result;
}
