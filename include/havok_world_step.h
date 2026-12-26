/* The game advances the physics world for one tick, then requests late updates for objects whose bodies
   may have moved. */

#ifndef HAVOK_WORLD_STEP_H
#define HAVOK_WORLD_STEP_H

/* Do nothing without a physics world. After the step, visit bodies on active islands and those that
   fell asleep during the step and are still asleep. A body without an island counts as asleep.
   Request a late object update only if the body's component is in the world. */
void __fastcall havok_world_step();

#endif
