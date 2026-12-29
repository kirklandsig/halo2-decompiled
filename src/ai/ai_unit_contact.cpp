// @flags /O2 /arch:SSE /Gr
// Reports contact between a biped and another unit to their actors.

#include "object_kinds.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "physlib_components.h"
#include "ai_unit_contact.h"
#include "object_queries.h"
#include "ai_event_dispatch.h"

// Reports contact to each unit's actor. An actor reacts only if it already has a link
// to its group's record of the other unit. This link is called a prop reference.
// When the contacted unit has a driver, both reports use the driver.
// physlib_object_get finds any object by its index, with or without a physics body.
// @retail 0x1c9c00
void ai_on_unit_contact(long object_index, long biped_index)
{
	if (g_ai_shared_state->active && object_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
		if (unit)
		{
			long contact_unit_index = unit->driver_index == NONE ? object_index : unit->driver_index;
			if (contact_unit_index != NONE)
			{
				s_unit_record *contact_unit = (s_unit_record *)physlib_object_get(contact_unit_index);
				s_unit_record *biped = (s_unit_record *)physlib_object_get(biped_index);
				if (biped->actor_index != NONE)
					ai_event_on_unit_contact(contact_unit_index, biped->actor_index);
				if (contact_unit->actor_index != NONE)
					ai_event_on_unit_contact(biped_index, contact_unit->actor_index);
			}
		}
	}
}
