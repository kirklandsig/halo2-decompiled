// @flags /O2 /arch:SSE /Gr
/* Tests whether an object that is kept from dying has no health left, for scripts that ask this about an
   object or about AI actors. */

#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "object_vitality_floor.h"
#include "simulation_update_minimum_size.h"

#define k_vitality_floor_threshold 0.0002f

enum { _object_cannot_die_bit = 14 };

/* the start of the damage info in an object's model, which object_get_damage_info returns */
struct s_damage_protection_definition
{
	byte : 7;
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
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		s_damage_protection_definition *definition = (s_damage_protection_definition *)object_get_damage_info(object_index);

		if (TEST_FIELD_BIT((object->vitality_flags_word >> (long)_object_cannot_die_bit) & 1) ||
			(definition && TEST_FIELD_BIT(definition->prevents_death)))
		{
			if (k_vitality_floor_threshold >= object->body_vitality)
				result = true;
		}
	}

	return result;
}
