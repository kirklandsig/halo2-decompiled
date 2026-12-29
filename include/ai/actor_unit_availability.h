/* Tells whether an actor's unit is too busy to start something new. */

#ifndef ACTOR_UNIT_AVAILABILITY_H
#define ACTOR_UNIT_AVAILABILITY_H

/* Return true if the unit's current animation blocks a new action.
   Return false if the actor has no unit. */
bool __fastcall actor_has_uninterruptible_animation(long actor_index);

#endif
