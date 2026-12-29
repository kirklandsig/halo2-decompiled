/* Applies collision damage to objects and breakable surfaces. The struck object can also take over the
   damage owner of a movable object that hits it. Of those that can deal collision damage, the one with
   the strongest impulse passes on its damage owner if its adjusted speed exceeds the struck object's.
   Each speed includes that object's recent impact bonus. The damage owner gets the credit for the damage. */

#ifndef PHYSLIB_COMPONENT_COLLISION_DAMAGE_H
#define PHYSLIB_COMPONENT_COLLISION_DAMAGE_H

/* Applies collision damage to the component's own object, the fixed or keyframed objects it hits
   and breakable surfaces. Keyframed bodies follow prescribed motion. Fixed and keyframed bodies
   count as world contacts.
   The strongest world and movable-object impulses determine the damage. An impact counts as
   recent for 0.35 seconds, rounded to ticks. Each new impact restarts the timer. While it runs,
   both impulses get a bonus equal to the highest speed recorded in the series. A successful
   damage event can shorten the interval to the end of the current tick.
   Skips components without contacts or active bodies and bipeds with stable support. Also skips
   the tick of a full physics component rebuild and the next three ticks. */
void __fastcall physlib_component_apply_collision_damage(long component_index);

#endif
