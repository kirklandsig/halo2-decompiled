// @flags /O2 /Gr
// Tells whether a biped stands steadily on another object, such as a moving platform.

#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "biped_platform_contact.h"

enum
{
	_was_carried_by_platform_bit = 1,
	_carried_by_platform_bit = 2
};

// The biped must already have a settled carrier. A ride this tick or last
// keeps that support valid while the current contact changes.
// @retail 0xe58e0
bool biped_has_stable_support(long unit_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(unit_index);
	long settled_carrier = biped->settled_carrier_index;
	bool result = false;

	if (settled_carrier != NONE)
	{
		word rigid_body_flags = biped->rigid_body_flags;

		byte was_carried = (byte)(rigid_body_flags >> _was_carried_by_platform_bit);
		byte carried_this_tick = (byte)(rigid_body_flags >> _carried_by_platform_bit);

		if (was_carried & 1)
			result = true;
		else if (carried_this_tick & 1)
			result = true;
		else if (settled_carrier == biped->carrier_object_index)
			result = true;
	}

	return result;
}
