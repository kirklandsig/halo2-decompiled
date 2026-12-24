// @flags /O2 /arch:SSE /Gr
/* OBJECT_VITALITY_FLOOR.CPP: an object state test (an outside function lane A's
   script evaluator 0x2a2010 needs) */

#include "base_definitions.h"
#include "globals.h"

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

/* what object_get_damage_info returns: flags in the first byte */
struct s_damage_protection_definition
{
	byte unknown0 : 7;
	byte prevents_death : 1;
};

long object_get_damage_info(long object_index);

// Tests whether the object or its model prevents death and body vitality is at or below 0.0002.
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
