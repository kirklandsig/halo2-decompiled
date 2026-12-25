/* The damage that the collisions of an object do: to the object itself, to the objects it hits and to
   breakable surfaces of the level. */

#ifndef HAVOK_COMPONENT_COLLISION_DAMAGE_H
#define HAVOK_COMPONENT_COLLISION_DAMAGE_H

/* Uses the strongest world and movable-object impulses to calculate damage, adding recent impact speed to
   the speed and impulse values. */
void __fastcall havok_component_apply_collision_damage(long component_index);

#endif
