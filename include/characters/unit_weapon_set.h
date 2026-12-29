/* A weapon selection travels from the player's controls to the unit as one four-byte value. */

#ifndef UNIT_WEAPON_SET_H
#define UNIT_WEAPON_SET_H

#include "base_definitions.h"
#include "layout_checks.h"

#pragma pack(push, 2)
/* The unit accepts a choice only for the current inventory version. Each hand names a slot
   from 0 to 3, or NONE for an empty hand. In player_action.h, weapon_index_byte reads the primary
   slot as an unsigned byte, with 0xff for NONE.
   The two hands cannot select the same occupied slot. */
struct s_unit_weapon_set
{
	union
	{
		long bits;
		struct
		{
			short identifier; /* Inventory version, wrapping from 15 to 0. NONE if no unit is selected. */
			char primary_index;
			char secondary_index;
		};
	};
};
CHECK_SIZE(s_unit_weapon_set, 0x4);
CHECK_OFFSET(s_unit_weapon_set, identifier, 0x0);
CHECK_OFFSET(s_unit_weapon_set, primary_index, 0x2);
CHECK_OFFSET(s_unit_weapon_set, secondary_index, 0x3);
CHECK_OFFSET(s_unit_weapon_set, bits, 0x0);
#pragma pack(pop)

#endif
