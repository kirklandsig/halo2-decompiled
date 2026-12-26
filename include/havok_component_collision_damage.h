/* Applies collision damage to objects and breakable surfaces. A faster moving object with the
   strongest qualifying movable-object impulse can also pass its damage owner to the struck object. */

#ifndef HAVOK_COMPONENT_COLLISION_DAMAGE_H
#define HAVOK_COMPONENT_COLLISION_DAMAGE_H

/* Applies the damage of a component's collisions: to its own object, to the fixed or keyframed objects it
   hits and to breakable surfaces. Fixed and keyframed bodies count as world contacts.
   The damage follows from the strongest world and movable-object impulses, to which the last impact adds
   its speed for 0.35 seconds rounded to ticks. Skips components without contacts or active bodies, bipeds
   with stable support, the tick of a full rebuild and the next three ticks. */
void __fastcall havok_component_apply_collision_damage(long component_index);

#endif
