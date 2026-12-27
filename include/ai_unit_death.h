/* Reports deaths to the dead actor's clump and handles death cries and incidents between
   allied teams. A clump is a group of actors that share a list of targets. */

#ifndef AI_UNIT_DEATH_H
#define AI_UNIT_DEATH_H

#include "base_definitions.h"

/* Replace queued speech for an actor or player with a death line request when AI is active.
   An allied kill can carry an incident with the line. Even if the request fails, notify the actor's
   clump within earshot and credit a known killer with up to one unit of damage from amount. */
void __fastcall ai_on_unit_killed(long unit_index, long attacker_index, short damage_type, real amount);

#endif
