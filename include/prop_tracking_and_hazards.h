/* How actors notice nearby objects, remember lost contacts and keep track of hazards. */

#ifndef PROP_TRACKING_AND_HAZARDS_H
#define PROP_TRACKING_AND_HAZARDS_H

/* Advances notice and memory timers for each prop. At most one gets a full sight check this tick.
   The current target is sampled even when another prop gets the check. */
void __fastcall actor_refresh_sight_and_memory(long actor_index);

#endif
