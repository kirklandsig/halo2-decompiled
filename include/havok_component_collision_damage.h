/* Applies collision damage to objects and breakable surfaces. A faster moving object with the
   strongest qualifying movable-object impulse can also pass its damage owner to the struck object. */

#ifndef HAVOK_COMPONENT_COLLISION_DAMAGE_H
#define HAVOK_COMPONENT_COLLISION_DAMAGE_H

/* Applies collision damage to the component's own object, the fixed or keyframed objects it hits
   and breakable surfaces. Keyframed bodies follow prescribed motion. Fixed and keyframed bodies
   count as world contacts.
   The strongest world and movable-object impulses determine the damage. Both get a bonus equal
   to the highest recorded speed in a series of recent impacts. Each impact restarts the interval
   of 0.35 seconds rounded to ticks. A successful damage event can shorten that interval to the
   end of the current tick. Skips components without contacts or active bodies, bipeds with stable
   support, the tick of a full rebuild and the next three ticks. */
void __fastcall havok_component_apply_collision_damage(long component_index);

#endif
