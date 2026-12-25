#ifndef UNIT_WEAPON_SET_H
#define UNIT_WEAPON_SET_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The weapons a unit is to hold: an identifier of the choice and the slots of its two weapons. */
#pragma pack(push, 2)
struct s_unit_weapon_set
{
	union
	{
		long bits;
		struct
		{
			short identifier;
			union { char primary_index; byte primary_slot; };
			union { char secondary_weapon_index; byte secondary_slot; };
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
