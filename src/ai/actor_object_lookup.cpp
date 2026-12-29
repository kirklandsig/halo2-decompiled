// @flags /O2 /Gr
/* Finds the actor that controls an object. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "actor_object_lookup.h"
#include "unit_record.h"
#include "creature_datum.h"
#include "swarm.h"

// Returns the index of the actor that controls the object, or NONE if there is none.
// Units store their actor directly. A swarm creature shares the actor in its AI block.
// @retail 0x1e3480
long actor_get_for_object(long object_index)
{
	long result = NONE;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

	if ((1 << object->signed_object_type) & k_object_unit_mask)
	{
		result = ((s_unit_record *)object)->actor_index;
	}
	else if (object->signed_object_type == _object_kind_creature)
	{
		s_object_ai_data *creature_ai_record;
		if (!((s_creature_datum *)object)->controller_type)
		{
			creature_ai_record = (s_object_ai_data *)((byte *)object + ((s_creature_datum *)object)->ai_offset);
		}
		else
		{
			creature_ai_record = NULL;
		}

		if (creature_ai_record)
		{
			result = creature_ai_record->actor_index;
		}
	}
	return result;
}
