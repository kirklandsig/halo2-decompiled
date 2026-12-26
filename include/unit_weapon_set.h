/* A weapon selection travels from the player's controls to the unit as one four-byte value. */

#ifndef UNIT_WEAPON_SET_H
#define UNIT_WEAPON_SET_H

#include "base_definitions.h"
#include "layout_checks.h"

#pragma pack(push, 2)
/* The unit accepts a choice only for the current inventory version. Each hand names a slot
   from 0 to 3, with NONE (0xff in the unsigned view) for an empty hand.
   The two hands cannot select the same occupied slot. */
struct s_unit_weapon_set
{
	union
	{
		long bits;
		struct
		{
			short identifier; /* Inventory version, wrapping from 15 to 0. NONE if no unit is selected. */
			union
			{
				char primary_index;
				byte primary_slot;
			};
			union
			{
				char secondary_weapon_index;
				byte secondary_slot;
			};
		};
	};
};
CHECK_SIZE(s_unit_weapon_set, 0x4);
CHECK_OFFSET(s_unit_weapon_set, identifier, 0x0);
CHECK_OFFSET(s_unit_weapon_set, primary_index, 0x2);
CHECK_OFFSET(s_unit_weapon_set, secondary_weapon_index, 0x3);
CHECK_OFFSET(s_unit_weapon_set, bits, 0x0);
CHECK_OFFSET(s_unit_weapon_set, primary_slot, 0x2);
CHECK_OFFSET(s_unit_weapon_set, secondary_slot, 0x3);
#pragma pack(pop)

#endif
