/* Damage from collisions with other objects, the world and breakable surfaces. */

#ifndef HAVOK_COMPONENT_COLLISION_DAMAGE_H
#define HAVOK_COMPONENT_COLLISION_DAMAGE_H

/* Fixed and keyframed bodies count as world contacts. Uses the strongest world and movable-object
   impulses, adding the last impact speed for 0.35 seconds rounded to ticks. Skips components without
   contacts or active bodies, bipeds with stable support, the tick of a full rebuild and the next three ticks. */
void __fastcall havok_component_apply_collision_damage(long component_index);

#endif
