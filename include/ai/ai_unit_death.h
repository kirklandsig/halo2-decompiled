/* Reports deaths to the dead actor's clump and handles death cries and incidents between
   allied teams. A clump is a group of actors that share a list of targets. */

#ifndef AI_UNIT_DEATH_H
#define AI_UNIT_DEATH_H

#include "base_definitions.h"

/* Clears queued speech and requests a death line for an actor or player while AI is active.
   A player's death clears both sides' speech queues. If an allied team killed an actor, the line can
   carry an incident, which can count toward breaking the alliance.
   The damage category affects who gets credit and how the incident counts.
   Even if the request fails, nearby clump members can hear about the death and the clump's
   record of the killer, if present, gains up to one unit of damage from amount. */
void __fastcall ai_on_unit_killed(long unit_index, long attacker_index, short damage_category, real amount);

#endif
