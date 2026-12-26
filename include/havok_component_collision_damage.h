/* Damage from collisions with other objects, the world and breakable surfaces. */

#ifndef HAVOK_COMPONENT_COLLISION_DAMAGE_H
#define HAVOK_COMPONENT_COLLISION_DAMAGE_H

/* Uses the strongest world and movable-object impulses and any recent impact speed. Skips components
   without contacts or active bodies, recent physics rebuilds and bipeds with stable support. */
void __fastcall havok_component_apply_collision_damage(long component_index);

#endif
