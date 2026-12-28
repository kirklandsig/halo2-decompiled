/* What the attacker and victim learn from a hit. */

#ifndef AI_UNIT_DAMAGE_H
#define AI_UNIT_DAMAGE_H

#include "base_definitions.h"

/* Report a hit to the attacker's and victim's actors. Ignore negative damage and hits while AI is inactive.
   A missing attacker or a nonunit gets no credit. For a unit, credit the gunner unless the
   damage category is 9 or there is no gunner. Then credit the driver or, failing that, the unit.
   Delayed peaks and hits in _damage_category_ignore_capacity_difficulty can still update the attacker
   but skip the victim's reaction.
   For a fresh hit pass the sum of body and shield damage and the address of the hit direction.
   For a delayed report pass the peak recent damage and a zero address. */
void __fastcall ai_on_unit_damaged(
	long unit_index, long attacker_index, word damage_type, real amount, long direction_address,
	bool is_delayed_report);

#endif
