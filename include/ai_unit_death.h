/* Tells the ai that a unit has died. */

#ifndef AI_UNIT_DEATH_H
#define AI_UNIT_DEATH_H

#include "base_definitions.h"

/* Drops queued speech for a dead actor or player unit and requests a death line (type 0). The actor's
   clump gets a death message (6) subject to hearing and adds at most 1 damage to its record of the
   killer if it has one. */
void __fastcall ai_on_unit_killed(long unit_index, long attacker_index, short damage_type, real amount);

#endif
