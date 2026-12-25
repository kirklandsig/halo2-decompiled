/* Tells whether an actor's unit is too busy to start something new. */

#ifndef ACTOR_UNIT_AVAILABILITY_H
#define ACTOR_UNIT_AVAILABILITY_H

/* An actor without a unit has no animation blocking new actions. */
bool __fastcall actor_has_uninterruptible_animation(long actor_index);

#endif
