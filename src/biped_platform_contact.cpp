// @flags /O2 /Gr
// Tells whether a biped stands steadily on another object, such as a moving platform.

#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "biped_platform_contact.h"

// Tells whether the biped still has stable support from another object.
// It needs a settled carrier, the last support object that a repeated contact confirmed. That must still be
// its current support object unless a platform carries the biped now or did last tick.
// @retail 0xe58e0
bool biped_has_stable_support(long unit_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(unit_index);
	long settled_carrier = biped->settled_carrier_index;
	bool result = false;

	if (settled_carrier != NONE)
	{
		word rigid_body_flags = biped->rigid_body_flags;

		byte was_carried = (byte)(rigid_body_flags >> (long)_was_carried_by_platform_bit);
		byte carried_this_tick = (byte)(rigid_body_flags >> (long)_carried_by_platform_bit);

		if (was_carried & 1)
			result = true;
		else if (carried_this_tick & 1)
			result = true;
		else if (settled_carrier == biped->carrier_object_index)
			result = true;
	}

	return result;
}
