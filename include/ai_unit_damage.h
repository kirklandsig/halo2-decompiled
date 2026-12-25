/* Tells the ai that a unit has been damaged. */

#ifndef AI_UNIT_DAMAGE_H
#define AI_UNIT_DAMAGE_H

#include "base_definitions.h"

/* Credit the gunner unless the damage type is 9 or there is no gunner, then the driver or the unit. */
void __fastcall ai_on_unit_damaged(
	long unit_index, long attacker_index, word damage_type, real amount, long direction,
	bool is_delayed_report);

#endif
