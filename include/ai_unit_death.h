/* Death cries, reports to the dead actor's clump and incidents between allied teams. */

#ifndef AI_UNIT_DEATH_H
#define AI_UNIT_DEATH_H

#include "base_definitions.h"

/* With AI active, replace queued speech for an actor or player with a death line request.
   An allied kill can carry an incident with the line. Even if the request fails, notify the actor's
   clump within earshot and credit a known killer with up to one unit of damage from amount. */
void __fastcall ai_on_unit_killed(long unit_index, long attacker_index, short damage_type, real amount);

#endif
