/* How actors notice nearby objects (props), remember lost contacts and keep track of hazards. */

#ifndef PROP_TRACKING_AND_HAZARDS_H
#define PROP_TRACKING_AND_HAZARDS_H

#include "layout_checks.h"

/* Updates the tracked hazard and each prop's notice and memory timers. Handles noticing props,
   losing sight of them, remembering them and forgetting them. When sight checks are enabled,
   the first prop to meet the priority threshold uses up the actor's one full sight check for
   the tick, even if it cannot be tested. The current target is sampled even when another
   prop gets the check. */
void __fastcall actor_refresh_sight_and_memory(long actor_index);

// actor_select_tracked_props sorts these records when there are more props than tracking slots.
struct s_tracking_candidate
{
	long prop_ref_index;
	short priority;
};
CHECK_SIZE(s_tracking_candidate, 8);
CHECK_OFFSET(s_tracking_candidate, priority, 4);

/* Compares two tracking candidates for a sort that puts higher priorities first.
   Returns 1 if the first priority is lower and -1 otherwise, even for equal priorities. */
int __cdecl prop_tracking_compare_priority(void const *first, void const *second);

#endif
